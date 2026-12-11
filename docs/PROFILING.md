# Profiling evan

This page is the measurement runbook: what the built-in frame statistics
report, how they are implemented, how to confirm findings with external GPU
tools, and how to reproduce the N=100 / N=1000 proof-of-concept runs. To find
the engine's actual limits (mesh count and pipeline count per frame-rate
threshold), see [`STRESS_TESTING.md`](STRESS_TESTING.md) and
`scripts/run-stress.sh`. For the measured history and the resulting decisions,
see [PERFORMANCE_AUDIT_EVAN.md](PERFORMANCE_AUDIT_EVAN.md#p3-results-measured).

## 1. Built-in frame statistics (`EVAN_STATS`)

Off by default. Everything below costs a single predictable branch per hook
when disabled.

| Variable | Default | Meaning |
| -------- | ------- | ------- |
| `EVAN_STATS` | off | Master switch: CPU phase timers, counters, GPU timestamps and the interval log. Any non-empty, non-`0` value enables it. |
| `EVAN_STATS_INTERVAL` | `120` | Frames per report window (one aggregated log record per window). |
| `EVAN_STATS_GPU` | on | `0` disables timestamp queries even when supported. |

```sh
EVAN_STATS=1 EVAN_STATS_INTERVAL=60 ./example
```

Every 60 frames one line is logged (nothing is logged per frame, never per
mesh):

```
evan stats: frames=120 | cpu_ms(avg): flush=0.01 pre=0.02 acq=0.05 wait=1.02 ubo=0.01 rec=0.84 recbuild=0.31 recenc=0.48 submit=0.03 renderwait=-- pres=0.04 post=0.00 | gpu_ms(avg): pass0=3.21 pass1=3.19 | meshes: total=1000 vis=998 culled=2 skip=0 | draws: calls=998 inst=420 pso=12 ds=12 | sync: calls=240 skip=238 | mesh_churn: +12/-12 | uploadwaits=1
```

Reading the line:

- `cpu_ms(avg)` — per-frame CPU phase averages:
  - `flush`: submitting pending uploads; `pre`: OpenXR preprocess
    (`xrWaitFrame` pacing); `acq`: swapchain image acquire;
    `wait`: waiting for the frame slot's in-flight fence (GPU back-pressure);
    `ubo`/`rec`/`submit`: per-view uniform update, recording and queue submit;
    `renderwait`: OpenXR end-of-frame wait; `pres`: present/`xrEndFrame`;
    `post`: OpenXR postprocess.
  - `recbuild`/`recenc`: the two halves of `rec`. `recbuild` covers producing
    the ordered draw list (culling, material resolution, sort-key
    finalization, sort); `recenc` covers turning it into commands (state
    binding and `vkCmdDrawIndexed*`). The difference between `rec` and
    `recbuild + recenc` is the command-buffer/render-pass prologue and
    `RessourceManager::sync()`. A large `recbuild` share means the cost is in
    the per-item CPU work, not in the draw commands.
- `gpu_ms(avg)` — per-pass GPU time from timestamp queries (`pass0`/`pass1`
  are view slots; in multiview the single pass covers both eyes). `--` means
  the device/report has no sample; with stats on, the first frames after a
  resize legitimately show `--` (queries read one slot-reuse later).
- `meshes`/`draws`/`sync`/`mesh_churn`/`uploadwaits` — per-frame counters:
  culling efficiency, draw-call and bind counts, `RessourceManager::sync()`
  calls vs skipped, `GPUMesh` creation/destruction churn, and blocking upload
  fence waits (the `vkQueueWaitIdle`-per-upload signal).
- `--` in any CPU phase means the backend has no sample for it (e.g.
  `renderwait` on GLFW).

How to read a frame:

- **CPU-bound**: `rec` (plus `sync` counters) dominates and `wait` is small —
  the renderer cannot record draws fast enough; look at the draw counters
  (`calls`, `pso`, `ds`) and the audit's P0/P1 CPU findings. Split it with
  `recbuild`/`recenc`: a large `recbuild` is draw-list work that scales with
  the mesh count, a large `recenc` scales with the draw count.
- **GPU-bound**: `gpu_ms` ≈ the frame budget while CPU phases are small —
  confirm with the GPU tools below (fill rate, bandwidth, draw-call count).
- **Serialized**: large `wait` + `renderwait` while `rec` is small — the
  CPU is idle waiting for the GPU; revisit synchronization findings (P0-03 /
  P1.5).
- Compare configurations without rebuilding: `EVAN_MULTIVIEW=off`,
  `EVAN_MSAA=1|2|4`, `EVAN_DEBUG_DISABLE_CULLING=1`,
  `EVAN_DEBUG_DRAW_LOG=1` (per-mesh trace, keep off for measurements).

The same data is available programmatically:
`renderer.getStats()` / `engine.getFrameStats()` return the current window
(phases in ns via `PhaseStats`, counters) for a host-side debug overlay.

### 1.1 How the instrumentation is built

`headers/evan/FrameStats.hpp` (with `sources/FrameStats.cpp`) defines the
data model; it is fixed-size and allocates nothing on the hot path:

- `PhaseStats` — `lastNs`, `totalNs`, `samples`, with `add()`,
  `resetWindow()` and `averageNs()`; a phase with no sample averages to `0`
  and is printed as `--`.
- `FrameStats` — `enabled`, `gpuAvailable`, the frame-level CPU phases
  (`transferFlush`, `preprocess`, `inFlightWait`, `acquire`, `updateUniform`,
  `record`, `submit`, `renderWait`, `present`, `postprocess`), the two halves
  of `record` (`recordBuild`, `recordEncode`), per-view-slot arrays for
  `updateUniformView`/`recordView`/`submitView`/`gpuPass`, and the window
  counters listed in §1. `resetWindow()` zeroes samples and counters and keeps
  `enabled`/`gpuAvailable`.

Timing uses a `ScopedTimer` holding a null `PhaseStats *` when stats are off:
one predictable branch in each direction, and `steady_clock::now()` only when
active. A frame costs roughly ten clock pairs (well under 1 µs) against an
11–16 ms budget.

| Phase | Measured window (call site in `Renderer::drawFrame`) |
| ----- | ---------------------------------------------------- |
| `transferFlush` | `TransferManager::flush()` |
| `preprocess` | `deviceBackend->preprocessFrame(...)` (XR: includes `xrWaitFrame` pacing) |
| `inFlightWait` | `vkWaitForFences(frame._inFlight)` at slot reuse |
| `acquire` | the whole acquire loop (`aquireImage` + `waitForImage`) |
| `updateUniform` | `updateUniformBuffer`/`updateMultiviewUniformBuffer`, per view |
| `record` | `resetCommandBuffer` + `recordCommandBuffer` per view (so it includes `RessourceManager::sync()`) |
| `recordBuild` | inside `recordCommandBuffer`: frustum setup, culling, material resolution, sort-key finalization, sort |
| `recordEncode` | instance-matrix pass, state binds, draw emission |
| `submit` | `vkQueueSubmit`, per view |
| `renderWait` | the XR end-of-frame `vkWaitForFences` (no sample on GLFW) |
| `present` | the `processFrame` loop (`xrEndFrame` / `vkQueuePresentKHR`) |
| `postprocess` | `deviceBackend->postprocessFrame(...)` |

Counters come from two places: the mesh/draw/bind counters are folded in from
the draw-list build (the same values `EVAN_DEBUG_DRAW_LOG` prints), and
process-wide relaxed atomics counted at their source (`RessourceManager::sync()`
calls/skips, `GPUMesh` construction/destruction, blocking upload waits), read
once per frame as deltas. Every increment sits behind the cached
`statsEnabled()` flag, so the disabled cost is one branch.

**GPU timestamps.** One `VkQueryPool` per `Frame` (per frame-in-flight) with
two timestamps per recorded pass, created only when stats and the device gate
allow it. The reset is *recorded* right after `vkBeginCommandBuffer`, the
timestamps bracket `vkCmdBeginRenderPass`/`vkCmdEndRenderPass`, and the readback
happens after that slot's fence, with
`VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT` —
`VK_QUERY_RESULT_WAIT_BIT` is never used. Ticks are converted with
`timestampPeriod`; devices with `timestampValidBits < 64` are read as 32-bit
and masked. The device gate is `timestampComputeAndGraphics` plus a non-zero
`timestampValidBits`; otherwise `gpuAvailable` is false and the report prints
`gpu=--`. The pool is destroyed in `Frame::cleanup()`, and no new
synchronization is introduced, because the existing slot fence already
guarantees both the reset and the readback are safe. In multiview one pass
covers both eyes, so the pair gets one sample reported as `pass0`; take per-eye
numbers with `EVAN_MULTIVIEW=off`.

**What is deliberately not instrumented.** Per-mesh or per-draw timers (they
would recreate the hot-loop cost this exists to measure — use RenderDoc/RGP),
GPU counters beyond per-pass timestamps, memory profiling, and telemetry.
There is no in-engine overlay: the accessor is the boundary and the overlay is
host-application work.

## 2. RenderDoc

Best for draw-call/state inspection and per-draw GPU timing.

1. Launch the app under RenderDoc (or set `ENABLE_VULKAN_RENDERDOC_CAPTURE=1`
   and press the capture hotkey in-app; on macOS capture the GLFW build).
2. Capture one frame.
3. Cross-check the event browser against the stats line: number of
   `vkCmdDrawIndexed`/`vkCmdDrawIndexedIndirect` calls (`draws.calls`),
   pipeline binds (`pso`), descriptor binds (`ds`), and the mesh count.
4. Use the GPU timing column for per-draw attribution; if a single mesh is
   the hotspot, the per-pass `gpu_ms` plus the event list identifies it.

## 3. Nsight Graphics (NVIDIA)

1. Start the app under Nsight Graphics (Vulkan capture).
2. Use the frame debugger for state, the GPU Trace for per-pass timing.
3. Confirm the `gpu_ms` breakdown (pass0/pass1) against the GPU Trace ranges,
   and check SM occupancy/bandwidth if a pass is GPU-bound.

## 4. Radeon GPU Profiler (AMD)

1. Enable the RGP layer/remote session, fetch a profile of a few frames.
2. Compare per-pass durations with the stats log; use the pipeline state and
   event timing views for per-draw attribution on RDNA hardware.

## 5. Validation and performance layers

Always capture with the validation layers active when investigating:

```sh
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation ./example
```

- **`VK_LAYER_KHRONOS_validation`**: API misuse, synchronization validation
  (`VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`) and
  GPU-assisted validation. The debug build enables validation by default.
- **Profiles layer** (`VK_LAYER_KHRONOS_profiles`): pin device capabilities
  (e.g. force `EVAN_MULTIVIEW`/`EVAN_MSAA` support on or off) to compare code
  paths deterministically.
- Vendor performance layers where available (e.g. `VK_LAYER_AMD_*`).

With stats enabled, a validation run must stay clean: the timestamp pool is
created only when `EVAN_STATS`/`EVAN_STATS_GPU` allow it, and queries are
read with `VK_QUERY_RESULT_WITH_AVAILABILITY_BIT` (never blocking).

## 6. PoC recipe — N=100 vs N=1000

The `poc` example ships the workload and `scripts/run-poc.sh`
drives it, so the whole run is one command:

```sh
scripts/run-poc.sh            # N=100 and N=1000, 7 windows each
```

It builds the example (which also copies `shaders/` and `textures/` next to
the binary), runs each N with `EVAN_STATS=1 EVAN_STATS_INTERVAL=60`, discards
the warm-up windows, averages the rest and writes `summary.md` plus the raw
logs under `build/poc-results/<timestamp>/`. `--mesh-counts`, `--interval`,
`--warmup`, `--windows`, `--frames` and `--out` override the defaults.

Run it by hand with the same knobs:

| Variable | Default | Meaning |
| -------- | ------- | ------- |
| `EVAN_POC_MESHES` | `0` | Cubes to spawn: one shared local-space mesh, one `Primitive` per object, placed on a grid in front of the camera through `Engine::setObjectTransform`. `0` keeps the empty scene. |
| `EVAN_POC_UNIQUE_MESHES` | `0` | `1` perturbs one vertex of every cube, so the geometry cache can no longer share one `GPUMesh` between the objects and the scene keeps one draw per mesh. This is the per-draw workload: the draw count cannot fall, so only the per-draw CPU cost matters. |
| `EVAN_POC_FRAMES` | `0` | Stop after that many frames and exit (`0` runs until the window is closed). Needed for a reproducible run that flushes its log. |

```sh
cd build/examples/poc
EVAN_STATS=1 EVAN_STATS_INTERVAL=60 \
  EVAN_POC_MESHES=1000 EVAN_POC_FRAMES=420 \
  UTILITY_LOG_LEVEL=info NO_COLOR=1 ./poc
```

The per-draw baseline adds the knob that defeats geometry sharing:

```sh
cd build/examples/poc
EVAN_STATS=1 EVAN_STATS_INTERVAL=60 EVAN_POC_MESHES=1000 \
  EVAN_POC_UNIQUE_MESHES=1 EVAN_POC_FRAMES=420 \
  UTILITY_LOG_LEVEL=info NO_COLOR=1 ./poc
```

`scripts/run-poc.sh --unique-meshes` runs the same workload through the
harness and reports `recbuild`/`recenc` next to `rec`, plus the two per-draw
checks (`recbuild <= 25 % of rec`, `rec per mesh <= 3.0 us`).

`UTILITY_LOG_LEVEL=info` matters in release builds (which suppress `info`)
and in debug builds (which otherwise log every upload); `NO_COLOR=1` keeps the
parsed values free of ANSI escapes. Keep the window size (800×600) and MSAA
the same for every N.

**Reference and control.** `enableValidationLayers` is `#ifdef NDEBUG`
(`headers/evan/EvanPlatform.hpp`), so a Debug build records with
`VK_LAYER_KHRONOS_validation` active and a Release build does not. Record both:

- the **reference** (Debug + validation) is what the P3 acceptance criteria
  were written against (see [PERFORMANCE_AUDIT_EVAN.md](PERFORMANCE_AUDIT_EVAN.md#p3-results-measured));
- the **control** (Release, validation off) is the engine's own recording
  cost — at N=1000 with 1000 distinct meshes it measures 0.49 ms against
  2.50 ms in the reference, so the layer and `-O0` are ~80 % of what the
  reference reports.

```sh
cmake -S . -B build-release -DBUILD_FOR_GLFW=ON -DBUILD_FOR_MACOS=ON \
  -DBUILD_EXAMPLES=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target poc -j
scripts/run-poc.sh --build-root build-release
scripts/run-poc.sh --build-root build-release --unique-meshes
```

New numbers are recorded on the control build and quoted with the reference
measured in the same session; never compare a number from one configuration
with a number from the other.

Counters in a `evan stats:` line are **sums over the window**, not per-frame
values (`cpu_ms`/`gpu_ms` are already per-frame averages), so divide them by
`frames=` before comparing; `run-poc.sh` does that.

One measurement note: the engine registers a debug ray object on the first
mouse-motion event even though this sample sets no event callback, so `draws
calls` reads N or N+1 depending on whether the pointer entered the window.

Fill the table (averages over the steady-state windows, churn-free ones):

| Metric | N=100 | N=1000 |
| ------ | ----- | ------ |
| `rec` (ms) | | |
| `recbuild` / `recenc` (ms) | | |
| `wait` (ms) | | |
| `gpu_ms` pass0 / pass1 | | |
| `draws.calls` / `inst` | | |
| `pso` / `ds` binds | | |
| `sync` calls / skip | | |
| `mesh_churn` | | |
| `uploadwaits` | | |
| measured FPS | | |

Variations worth running through the same harness (exported variables are
inherited by the example):

- `EVAN_MSAA=4` vs `EVAN_MSAA=1` — bandwidth cost of multisampling.
- `--unique-meshes` on the same N — the mergeable and the per-draw workloads
  side by side, which separates the `recenc` term (per draw) from the
  `recbuild` term (per mesh).
- `EVAN_DEBUG_DISABLE_CULLING=1` — culling effect at N=1000.
- `--mesh-counts "100 1000 5000"` — draw-call scaling on the same machine.
- The OpenXR stereo build — the only configuration that gives WS4 its
  per-view `rec` signal.

Record the results under [P3 results
(measured)](PERFORMANCE_AUDIT_EVAN.md#p3-results-measured) in
[`PERFORMANCE_AUDIT_EVAN.md`](PERFORMANCE_AUDIT_EVAN.md), next to the previous
session's numbers and its configuration.
