# evan — Vulkan/OpenXR Performance Audit

## Role in the rendering architecture

`evan` sits at the bottom of the rendering stack and owns everything GPU:

```text
xider (application) ──► guillaume (ECS/application shell) ──► evan (Vulkan/OpenXR)
                                                                   └── utility (shared types)
```

Key classes: `Engine`, `DeviceContext`, `ADeviceBackend` (+ `DesktopBackend`,
`XrDeviceBackend`), `ASwapchainContext` (+ `XrSwapchainContext`,
`DesktopSwapchainContext`), `Renderer`, `Frame`, `Scene`, `RenderObject`,
`GPUMesh`, `GPUMaterial`, `GPUTexture`, `RessourceManager`, `ViewSet`.

Responsibilities owned by `evan`:

- Vulkan instance/device/queue init: `DeviceContext` + backends
  (`DeviceContext.cpp`, `DesktopBackend.cpp`, `XrDeviceBackend.cpp`).
- OpenXR init/session: `XrDeviceBackend` (`XrDeviceBackend.cpp`).
- Command buffer creation/recording: `Frame` (`Frame.cpp`) and
  `Renderer::recordCommandBuffer` (`Renderer.cpp`).
- Submission/sync: `Renderer::drawFrame` (`Renderer.cpp`).
- Scene data: `Engine::addMesh/addModel/addText` →
  `Scene`/`RenderObject`/`GPUMesh`.

The boundary where scaling damage occurs is `guillaume`'s render systems calling
`evan::Engine::addMesh/addModel/addText`: each call builds a full
`RenderObject` → `GPUMesh` (staging buffer + `vkQueueWaitIdle`) and triggers a
`RessourceManager::sync()`.

---

## Executive summary

The dominant `evan` problem is **per-frame CPU work plus cache/queue
synchronization that scales linearly (or worse) with object count, amplified by
an unconditional 60 FPS sleep and a per-eye GPU stall on the OpenXR path**.

1. **Per-mesh logging inside the draw loop** (`Renderer::recordCommandBuffer`
   emits ~5 log lines per mesh per eye per frame) — the single largest
   object-count-scaling CPU cost.
2. **One draw call per mesh, full state re-bind, no culling/batching/instancing.**
3. **The CPU waits for the GPU between the two eyes and again before
   composition** (`Renderer::drawFrame`), fully serializing CPU recording and
   GPU execution in VR.
4. **`Engine::updateDeltaTime()` no longer sleeps to cap the loop at 60 FPS**
   (resolved by P0.2); the loop is paced by the presentation mechanism.
5. **`vkQueueWaitIdle` on every mesh upload / vertex update** drains the
   graphics queue for each new object.

Net: average FPS is CPU-bound and drops ~linearly with object count; VR frame
pacing is structurally unstable.

---

## Frame lifecycle (inside `evan`)

`guillaume::Application::routine` drives the loop; the `evan`-owned parts are:

- `evan::Engine::pollEvents` (`Engine.cpp`) → platform.
- `evan::Engine::update` (`Engine.cpp`):
  - `updateDeltaTime()` — measures delta; applies an opt-in limiter only when
    `setTargetFps()` is configured (`Engine.cpp`).
  - `handleViewportInput()`.
- `evan::Engine::render` → `Renderer::drawFrame` (`Renderer.cpp`).

`Renderer::drawFrame` (OpenXR):

- `preprocessFrame` → `xrWaitFrame` + `xrBeginFrame` + `xrLocateViews`
  (`XrDeviceBackend.cpp`).
- `vkWaitForFences` on the in-flight fence (`Renderer.cpp`).
- Per swapchain: `xrAcquireSwapchainImage` + `xrWaitSwapchainImage` with
  `XR_INFINITE_DURATION` (`XrSwapchainContext.cpp`).
- For each view/eye: `updateUniformBuffer` (memcpy), `resetCommandBuffer`,
  `recordCommandBuffer`, `vkQueueSubmit`.
- **Between eyes: `vkWaitForFences(..., UINT64_MAX)`** (`Renderer.cpp`).
- After eyes: **another `vkWaitForFences`** before release (`Renderer.cpp`).
- `processFrame` → `xrReleaseSwapchainImage`; `postprocessFrame` →
  `xrEndFrame`.

Desktop path is the same minus the OpenXR calls, with
`vkAcquireNextImageKHR`/`vkQueuePresentKHR`.

---

## Ranked findings

| Rank | Bottleneck | Confirmed? | Where |
| ---- | ---------- | ---------- | ----- |
| 1 | Per-mesh logging in the draw loop | CONFIRMED | `Renderer.cpp:675-748` |
| 2 | Per-eye + pre-composition GPU fence waits (no pipelining) | CONFIRMED | `Renderer.cpp:219-245` |
| 3 | 60 FPS sleep in the frame loop | RESOLVED | `Engine.cpp`; `DesktopSwapchainImage.cpp` |
| 4 | One draw call + full state re-bind per mesh; no culling/batching/instancing | CONFIRMED | `Renderer.cpp:675-748` |
| 5 | `Scene::getMeshes()` reallocates per frame | CONFIRMED | `Scene.cpp:69-80` |
| 6 | `RessourceManager::sync()` per frame + per object-add (map copies + prefix scans) | CONFIRMED | `RessourceManager.cpp:77-174`; `Engine.cpp:139,166,190,222,238` |
| 7 | `vkQueueWaitIdle` on every mesh upload / vertex update | CONFIRMED | `ADeviceBackend.cpp:214-241`; `GPUMesh.cpp:80,161` |
| 8 | 4× MSAA + blending on all geometry, 2× full passes (no multiview) | RESOLVED (MSAA + blending + multiview, auto-gated on device/runtime support) | `DeviceContext.cpp` (MSAA opt-in); `Renderer.cpp` (`PipelineVariant`, depth-sorted draws, single multiview submission); `XrSwapchainContext.cpp` (layered swapchain) |
| 9 | `GPUMaterial::getDescriptorSets()` returns vector by value | RESOLVED | `GPUMaterial.hpp:150`; `Renderer.cpp:876,1035` |
| 10 | No `VkPipelineCache` (pipelines created with `VK_NULL_HANDLE`) | RESOLVED | `DeviceContext.cpp`; `Renderer.cpp` |

---

## Object scaling analysis

Let N = meshes, M = materials, V = views per frame (1 desktop, 2 OpenXR),
E = resource-provider element count.

Per frame, in `Renderer::recordCommandBuffer`:

- `scene.getMeshes()` (`Scene.cpp:69`) builds a fresh
  `std::vector<shared_ptr<GPUMesh>>`, copying every mesh's `shared_ptr` —
  **O(N) with heap reallocation** (no `reserve`).
- Per mesh: `_ressourceManager->getMaterial` (hash lookup), two `_pipelines`
  map lookups, `vkCmdBindPipeline`, `vkCmdBindVertexBuffers`,
  `vkCmdBindIndexBuffer`, optional descriptor bind, `vkCmdPushConstants`,
  `vkCmdDrawIndexed`, and **~5 log statements**.
- Per frame: **~6 Vulkan calls + 5 formatted/flushed log records per mesh**,
  times V.

Per frame, `_ressourceManager->sync()` (`Renderer.cpp`, once per view):

- Copies `_shaders`, `_materials`, `_textures` maps **by value**.
- For each material calls `_ressourceProvider->getShaderID(name)`, which scans
  `_elementsIDs` with `starts_with` — **O(M·E)**.

Renderer scaling (static analysis of the pre-P3 build; the measured shape
after #175–#177 follows):

- Draw-call scaling: **O(N)** (no culling/batching/instancing).
- CPU recording scaling: **O(N · V)** with a very large constant (logging +
  state calls).
- Resource sync scaling: **O(V · M · E)** per frame, independent of N but paid
  every frame.
- Object *addition* cost: `addMesh/addModel/addText` runs `sync()` and
  constructs a `GPUMesh` with staging buffer + `copyBuffer` →
  `vkQueueWaitIdle`. Adding N objects at once is **O(N·(M·E + GPU sync))**.

**Measured shape after #175–#177** ([P3 results](#p3-results-measured),
medians of five interleaved runs, Apple M3 / MoltenVK):

| N | workload | `rec` (ms) | `rec`/mesh or draw | `draws` | `pass0` (ms) |
| - | -------- | ---------- | ------------------ | ------- | ------------ |
| 100 | one shared `GPUMesh`, merged | 0.25 | 2.5 µs per mesh | 1 | 0.08 |
| 1000 | one shared `GPUMesh`, merged | 0.76 | 0.76 µs per mesh | 1 | 0.09 |
| 100 | distinct meshes | 0.71 | 7.1 µs per draw | 100 | 0.13 |
| 1000 | distinct meshes | 2.50 | 2.50 µs per draw | 1000 | 0.26 |

Reference configuration (Debug + validation); the Release/validation-off
control measures the same workloads at 0.20 ms (merged, N=1000) and 0.49 ms
(1000 draws), i.e. 0.49 µs per draw. Three terms remain:

- **`recbuild` — O(N), per mesh.** Frustum setup, culling, material cache
  lookup, sort-key finalize and sort: 0.70 ms for 1000 meshes at N=1000 (0.17
  ms in the control), independent of how many draws the scene needs. The
  2026-10-29 record fitted `rec(N) ≈ 0.44 ms + 5.36 µs·N`; the per-mesh term
  is now 0.76 µs (reference) and 0.20 µs (control) at N=1000, and `recbuild`
  is the only term that still scales with the object count.
- **`recenc` — O(draws), per draw.** 0.02 ms for the merged scene and 1.72 ms
  for 1000 distinct meshes in the reference configuration (0.28 ms in the
  control). This is the draw-submission term; 2.50 µs per draw in the
  reference and 0.49 µs in the control, against 3.0 µs targeted by #176.
- **GPU — O(draws) but small.** `pass0` 0.09 ms merged, 0.26 ms with 1000
  distinct draws, so the recorder still saturates well before the GPU.

Draw-call count therefore no longer decides the CPU cost of identical
geometry (one instanced draw), and for distinct geometry it is priced at
~0.5–2.5 µs per draw instead of a shared per-draw state rebind.

---

## CPU bottlenecks

- **Logging in hot loops (CONFIRMED, highest impact).** ~5 formatted+flushed
  log lines per mesh per eye. Call sites: `Renderer.cpp:676,696,705,713,744`.
  (The logger itself is `utility` — see the utility audit.)
- **Per-frame allocation in `Scene::getMeshes()`** (`Scene.cpp:69`).
  `GPUMaterial::getDescriptorSets()` previously returned a `std::vector` by
  value; it now returns a const reference (`GPUMaterial.hpp:150`).
- **`RessourceManager::sync()` map copies + `getShaderID` prefix scan**
  (`RessourceManager.cpp:89-95,121`) every frame and on every object add.
- **`std::map`/`unordered_map` lookups per mesh** for material and pipeline
  (`Renderer.cpp:679,689,700`). `_pipelines` is `std::map` (tree), so each
  lookup is O(log P).
- **`Engine::updateDeltaTime()` no longer sleeps by default** — the loop is
  paced by vsync (desktop FIFO) or `xrWaitFrame` (OpenXR); an opt-in
  `setTargetFps()` limiter is available.

Not significant: `getPipelineLayer()` returning `std::string` by value
(`RenderObject.hpp:107`) is not on a hot path.

---

## GPU bottlenecks

Static analysis cannot prove GPU bottlenecks; these are hypotheses to confirm
with timestamps/RenderDoc:

- **Culling** (frustum/distance/occlusion): implemented; every mesh is tested
  against the frustum of each view covered by the pass.
- **Instancing/batching** — identical meshes are separate draws unless they
  share pipeline, material and geometry, in which case they are merged.
- **Multiview** — implemented: stereo renders both eyes in one pass over a
  layered swapchain when the OpenXR runtime accepts one (see
  [Stereo rendering](ARCHITECTURE.md#stereo-rendering-multiview)); the
  two-pass path remains the fallback and
  `EVAN_MULTIVIEW=off` forces it for comparison. The GPU-time and
  invocation-count deltas are still to be measured.
- **MSAA is opt-in** (`DeviceContext::setMsaaSamples`, `RenderSettings`), one
  sample by default. A single-sampled desktop swapchain renders straight into
  the swapchain image (`ColorAttachmentMode::DirectToSwapchain`): no
  multisampled color image, no resolve pass, no multiplied depth bandwidth.
  `EVAN_MSAA=1|2|4` measures the difference without a rebuild. The OpenXR
  context still uses whatever sample count the runtime recommends when it only
  hands out multisampled swapchain images.
- **Blending is opt-in per pipeline.** Each shader has an opaque and an
  alpha-blended variant (`Renderer::PipelineVariant`), selected from the
  material's `AlphaMode`. Opaque draws keep depth writes, blended draws do not,
  and the opaque pass is ordered front-to-back (depth bucketed, so state
  batching survives), the blended pass back-to-front.
- **Measurement still pending:** the bandwidth and ROP deltas above are still
  hypotheses until confirmed with GPU timestamps or a RenderDoc capture at N =
  100 and N = 1000, at 1× vs 4× and blend on vs off.
- Uniform buffer read per vertex with an identity `model` matrix
  (`Renderer.cpp:597`), so world transforms are baked on the CPU — the GPU does
  no per-instance transform, but the CPU must regenerate geometry on pose
  change.

Because draw-call count is the only thing that scales with N on the GPU side,
the GPU is likely **not** the first bottleneck until N is large; the
CPU/queue-idle path saturates first.

---

## Vulkan bottlenecks

- **Command buffers:** one primary command buffer per frame, **shared across
  eyes** (`Frame.hpp`, `Frame.cpp`). This forces the inter-eye fence wait in
  `drawFrame` (`Renderer.cpp:219-230`). No multithreaded recording; no
  secondary buffers. Reset strategy is fine
  (`VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT`).
- **Draw calls:** `vkCmdDrawIndexed` per mesh, no indirect/multi-draw.
- **Descriptors:** allocated once per material per frame-in-flight
  (`GPUMaterial.cpp`) — correct; not per draw. But `getDescriptorSets()` copies
  the vector by value on bind (`GPUMaterial.cpp:158`), and the `materialBound`
  guard (`Renderer.cpp:727`) is a **correctness bug** (descriptors are bound
  only once per material per frame; if materials interleave, the wrong set
  stays bound). No descriptor indexing/bindless.
- **Pipelines:** created once at init, one per shader (`Renderer.cpp`). A
  device-level `VkPipelineCache` is created with the device, passed to every
  `vkCreateGraphicsPipelines` call, and persisted across runs next to the
  platform cache directory (`PipelineCache.hpp`, `DeviceContext.cpp`); a blob
  from another device, driver version or vendor is detected from its header and
  discarded. Dynamic state used for viewport/scissor/cull (good).
  `vkCmdBindPipeline` redundantly re-issued per mesh even when unchanged.
- **Buffers:** vertex/index buffers are device-local via staging (correct), but
  every mesh does its own staging buffer + `vkQueueWaitIdle`
  (`GPUMesh.cpp:80`, `ADeviceBackend.cpp:233`). No persistent mapping for
  uploads, no ring buffer, no shared staging. UBO is host-coherent and mapped
  once (good, `Frame.cpp`).
- **Synchronization:** `vkQueueWaitIdle` in `endSingleTimeCommands`
  (`ADeviceBackend.cpp:233`) used for every buffer copy, image transition, and
  mipmap chain. `vkWaitForFences` with `UINT64_MAX` between eyes and before
  present. `vkDeviceWaitIdle` only at teardown (fine). No timeline semaphores.

---

## OpenXR bottlenecks

- `xrWaitFrame` → CPU work → `xrBeginFrame` → … → `xrEndFrame` ordering is
  correct, but the render is not pipelined.
- **Per-eye fence wait (CONFIRMED):** after submitting eye 0 the CPU blocks on
  the in-flight fence before recording eye 1 (`Renderer.cpp:219-230`).
- **Pre-composition fence wait (CONFIRMED):** `waitOnImageAvailable == false`
  for OpenXR, so the code waits for the render submission to finish before
  releasing swapchain images / `xrEndFrame` (`Renderer.cpp:236-245`). The GPU
  is fully drained every frame.
- **`xrWaitSwapchainImage` with `XR_INFINITE_DURATION`**
  (`XrSwapchainContext.cpp`) — a missed frame blocks indefinitely.
- Predicted display time is used for `xrLocateViews` and `xrEndFrame`
  (correct), but the **60 FPS sleep** means the app often cannot hit the
  predicted time, forcing the compositor into reprojection.
- **Two separate swapchains** (one per eye) and two render passes; no
  multiview.
- View/pose updates are cheap (`syncViewSet`, `XrSwapchainContext.cpp`) — fine.

**Effect on frame pacing:** frame time is `CPU_record + GPU_execute`
(serialized), not `max(CPU, GPU)`. A stable 72/90 Hz budget is impossible; the
compositor will reproject or drop frames.

---

## Memory and allocation analysis

- **Per-frame heap traffic (CONFIRMED):** `Scene::getMeshes()` vector +
  `shared_ptr` copies (`Scene.cpp:71-79`); `RessourceManager::sync()` three
  full map copies (`RessourceManager.cpp:89-94`); `getDescriptorSets()` vector
  copies; `_capturedViewportEvents` vector growth (`Engine.cpp:360`).
- **Per-object-add heap traffic:** a new `RenderObject`, a new `GPUMesh` per
  mesh, staging buffer + device memory alloc/free, `std::map` node insert in
  `Scene::_objects` (`Scene.cpp:44`).
- Data structures are AoS and pointer-heavy (`shared_ptr<GPUMesh>`,
  `std::map<uint32_t, shared_ptr<...>>`) — cache-unfriendly but secondary to
  the allocation/GPU-upload churn.
- No arenas/pools for transient frame data.

---

## Synchronization analysis

| Call | Location | Impact |
| ---- | -------- | ------ |
| `vkWaitForFences(UINT64_MAX)` between eyes | `Renderer.cpp:221` | Serializes CPU/GPU per eye; ~1 frame stall |
| `vkWaitForFences(UINT64_MAX)` before present (OpenXR) | `Renderer.cpp:238` | Full GPU drain per frame |
| `vkQueueWaitIdle` per buffer copy | `ADeviceBackend.cpp:233` | Full queue drain on every mesh/texture upload |
| `xrWaitSwapchainImage(XR_INFINITE_DURATION)` | `XrSwapchainContext.cpp` | Unbounded block on missed frames |
| Fence-per-frame + semaphores per swapchain | `Frame.cpp` | Reasonable, but `MAX_FRAMES_IN_FLIGHT=2` overlap is defeated by the per-eye waits |

`MAX_FRAMES_IN_FLIGHT = 2` (`EvanPlatform.hpp`) is correct in principle, but
the shared command buffer + per-eye fence wait collapses it to effectively one
frame in flight during stereo.

---

## Optimization roadmap

### P0 — Critical

| # | Problem | Evidence | Why it hurts | Impact | CPU/GPU | Difficulty | Risk | Effort | Benchmark |
| - | ------- | -------- | ------------ | ------ | ------- | ---------- | ---- | ------ | --------- |
| P0.1 | Per-mesh logging in draw loop | `Renderer.cpp:676-745` | ~5 formatted+flushed log lines per mesh per eye | Very high, linear in N | CPU | Easy | Low | 0.5–1 day | Frame time with/without logs at N=100/1000 |
| P0.2 | Remove 60 FPS sleep | Done: `Engine.cpp` (opt-in limiter), `DesktopSwapchainImage.cpp` (FIFO default) | Caps loop; VR can't hit 72/90 Hz; +16 ms latency | High | CPU | Done | Low | 0.5 day | Frame-time histogram; compositor reprojection |
| P0.3 | Per-eye + pre-present fence waits | `Renderer.cpp:219-245` | Serializes CPU/GPU; unstable pacing | High | Both/sync | Medium | Medium | 2–4 days | GPU idle gaps; CPU vs GPU frame time |
| P0.4 | `RessourceManager::sync()` per frame & per add | `RessourceManager.cpp:77-174`; `Engine.cpp:139,166,190,222,238` | Map copies + O(M·E) scans every frame | High | CPU | Easy | Low | 1–2 days | `sync()` call count + time |

### P1 — High impact

| # | Problem | Evidence | Impact | Difficulty | Effort |
| - | ------- | -------- | ------ | ---------- | ------ |
| P1.1 | No culling; all meshes drawn | `Renderer.cpp:675` | GPU + CPU linear in N | Medium | 3–5 days |
| P1.2 | `Scene::getMeshes()` allocates per frame | `Scene.cpp:69` | O(N) allocation/copies per view | Easy | 1 day |
| P1.3 | Done: batching/instancing (geometry cache + shader-gated merged runs, #175); measured `draws` 1000 → 1 and `rec` 5.95 → 0.76 ms at N=1000 ([P3 results](#p3-results-measured)) | `Renderer.cpp`; `GeometryCache` | Draw-call + CPU overhead (removed for identical geometry) | Medium–Hard | 1–2 weeks |
| P1.4 | Done: `getDescriptorSets()` returns const reference | `GPUMaterial.hpp:150`; `Renderer.cpp:876,1035` | Allocation per material bind (removed) | Done | Done |
| P1.5 | `vkQueueWaitIdle` per upload | `ADeviceBackend.cpp:233` | Queue drain on every upload | Medium | 3–5 days |
| P1.6 | Done: `VkPipelineCache` created on the device, used by every pipeline and persisted across runs | `PipelineCache.hpp`; `DeviceContext.cpp`; `Renderer.cpp` | Startup + runtime compile | Done | Done |
| P1.7 | Done: MSAA is opt-in (1× default) and blending only on alpha pipelines | `RenderSettings.hpp`; `DeviceContext.cpp`; `Renderer.cpp` | Bandwidth/ROP (removed by default; measure the delta) | Done | Done |

### P2 — Medium impact

- P2.1 Two command buffers per frame to remove inter-eye serialization
  (`Renderer.cpp`/`Frame`).
- P2.2 Move per-object transforms to a GPU instance/SSBO buffer (enables
  P1.3).
- P2.3 `VK_KHR_multiview` for stereo.
- P2.4 Done: draws are split opaque/alpha and depth-ordered inside each group
  (`Renderer.cpp`); revisit the ordering once P1.3 batching lands, since
  state-first ordering batches more but overdraws more.
- P2.5 Replace `std::map` `_pipelines` with a flat array indexed by shader ID
  (`Renderer.cpp`).

### P3 — Low impact (do later)

What is resolved, what remains and the measured gates for the deferred items
are recorded in [P3 results](#p3-results-measured) below.

- Object pools/arenas for `RenderObject`/`GPUMesh` — still open; the geometry
  cache reduced startup churn to `+1/-0` for identical content and to
  `+N/-0` for distinct content.
- SoA/contiguous scene storage instead of `shared_ptr` maps.
- `getPipelineLayer()` by value, `getUniformBuffers()` by value.
- Done: frame-build scratch reuse, dense object registry and getter cleanup.
- Multithreaded command recording — measured and kept deferred: with 1000
  distinct meshes a stereo frame records ≈1.0 ms in the validation-off
  control, ≈9 % of the 90 Hz budget, inside the ≈15 % trigger (the XR stereo
  per-view split is still missing).
- Timeline semaphores, bindless/descriptor indexing — measured and kept
  deferred: `wait` ≤0.30 ms, one submission per frame, `ds` = 1 per draw run
  at both N and both workloads.
- Done: draw-list build and per-draw recording (#176) — `rec`/draw 5.95 →
  2.50 µs in the reference configuration, 0.49 µs in the control.
- Fix the `materialBound` correctness bug (`Renderer.cpp`) — done; the bind
  site now resolves the descriptor set once per command buffer.

---

## Instrumentation recommendations (evan-scoped)

Implemented: off-by-default CPU phase timers in `Renderer::drawFrame`,
per-frame counters, non-blocking GPU timestamp queries and one aggregated log
record every N frames. The fields, the device gate and the internal design are
in [PROFILING.md](PROFILING.md#11-how-the-instrumentation-is-built), which is
also the tooling runbook.

- **`Renderer::drawFrame`**: timestamp preprocess, acquire, per-view
  `updateUniformBuffer`/`recordCommandBuffer`/`vkQueueSubmit`, fence waits,
  present. Separates CPU record from GPU wait.
- **Counters** exposed via a debug overlay or log every N frames: visible
  meshes, draw calls (`vkCmdDrawIndexed` count), pipeline binds, descriptor
  binds, `sync()` calls, `GPUMesh` creations/destructions, `vkQueueWaitIdle`
  count.
- **GPU timestamps**: `VkQueryPool` with `vkCmdWriteTimestamp` around the
  render pass per eye, read back with `VK_QUERY_RESULT_WITH_AVAILABILITY_BIT`
  (never blocking).
- **External tools**: RenderDoc (draw-call/state inspection, GPU timing),
  Nsight Graphics / Radeon GPU Profiler (GPU-bound confirmation),
  `VK_LAYER_KHRONOS_validation` + profiles/performance layers.

---

## Expected impact

- **P0.1 (logging):** likely the largest single win; at N=1000 meshes could be
  tens of milliseconds/frame.
- **P0.2 (sleep):** removed the 60 FPS ceiling; VR gains ~16 ms of headroom.
- **P0.3 (fence waits):** converts serialized `CPU+GPU` frame time to roughly
  `max(CPU, GPU)`, stabilizes pacing. Especially large on OpenXR.
- **P0.4 (`sync`):** removes per-frame `O(M·E)` work and map allocations.
- **P1.x:** draw-call and bandwidth reductions; effect grows with N.

The estimates above predate the P3 instrumentation. The measured record is in
[P3 results](#p3-results-measured): at N=1000 the validation-off control
records a merged 1000-mesh scene in 0.20 ms and 1000 distinct meshes in
0.49 ms, against 5.95 ms on the pre-optimization build; `gpu pass0` is
0.09–0.26 ms, so the CPU recorder, not the GPU, is still the wall.

---

## P3 results (measured)

The PoC runs behind the P3 decisions, condensed from the measurement sessions.
The procedure is in [PROFILING.md](PROFILING.md) §6; `scripts/run-poc.sh`
reproduces every number below.

**Environment and method.** Apple M3, macOS 27.2, MoltenVK from Vulkan SDK
1.4.304.1, window 800×600, one view, `EVAN_STATS=1 EVAN_STATS_INTERVAL=60`,
420 frames per run (7 windows of 60). The `poc` example spawns N cubes from one
shared local-space mesh, one `Primitive` per object, placed through
`Engine::setObjectTransform`; `EVAN_POC_UNIQUE_MESHES=1` perturbs one vertex per
cube so the geometry cache cannot share geometry and one draw per mesh remains.
Windows 1–2 are warm-up and any window showing `mesh_churn` is dropped;
counters are window sums and are divided by `frames=` before averaging. Two
configurations are always recorded: the **reference** (Debug,
`VK_LAYER_KHRONOS_validation` active) and the **control** (Release, validation
off), which is the engine's own cost.

**Baseline, before the optimizations** (per-object `GPUMesh`, one draw per
mesh):

| N | `rec` (ms) | `rec`/draw | `submit` (ms) | `wait` (ms) | `gpu pass0` (ms) | `draws` | `pso`/`ds` | churn | upload waits |
| - | ---------- | ---------- | ------------- | ----------- | ---------------- | ------- | ---------- | ----- | ------------ |
| 100 | 0.98 | 9.8 µs | 7.00 | 0.02 | 0.17 | 101 | 1 / 1 | +0/-0 | 0 |
| 1000 | 5.80 | 5.8 µs | 2.24 | 0.02 | 0.62 | 1000 | 1 / 1 | +0/-0 | 0 |

`rec` grew 5.9× for 10× N, `wait` stayed at 0.02 ms and one submission covered
the frame, so nothing waited on the GPU: the desktop cost was single-threaded
command recording growing with the scene, plus one `GPUMesh` and two device
allocations per object at startup. This session ran on an idle host; the same
build re-measures at 5.95 ms for N=1000 in the interleaved session below, so
the ratios transfer and the absolutes are load-sensitive.

**After #175 (geometry cache + shader-gated merged runs), #176 (draw-list
build and per-draw recording) and #177 (culling policy).** Medians of five
interleaved runs:

| Workload | N | build | `rec` (ms) | `rec`/mesh or draw | `recbuild` (ms) | `recenc` (ms) | `draws` | `pass0` (ms) |
| -------- | - | ----- | ---------- | ------------------ | --------------- | ------------- | ------- | ------------ |
| shared | 100 | before | 1.62 | 16.2 µs/mesh | – | – | 100 | 0.13 |
| shared | 100 | after | 0.25 | 2.5 µs/mesh | 0.14 | 0.04 | 1 | 0.08 |
| shared | 1000 | before | 5.95 | 5.95 µs/mesh | – | – | 1000 | 0.23 |
| shared | 1000 | after | 0.76 | 0.76 µs/mesh | 0.70 | 0.02 | 1 | 0.09 |
| distinct | 100 | before | 1.62 | 16.2 µs/draw | – | – | 100 | 0.13 |
| distinct | 100 | after | 0.71 | 7.1 µs/draw | 0.16 | 0.46 | 100 | 0.13 |
| distinct | 1000 | before | 5.95 | 5.95 µs/draw | – | – | 1000 | 0.23 |
| distinct | 1000 | after | 2.50 | 2.50 µs/draw | 0.59 | 1.72 | 1000 | 0.26 |
| shared | 1000 | control | 0.20 | 0.20 µs/mesh | 0.17 | 0.01 | 1 | 0.11 |
| distinct | 1000 | control | 0.49 | 0.49 µs/draw | 0.17 | 0.28 | 1000 | 0.74 |

**Acceptance, and what it means.**

- Every milestone criterion is met: `draws` 1000 → 1 and `instancedDraws` 1 on
  the mergeable scene, startup `mesh_churn` `+1000` → `+1`, `pso`/`ds` = 1 per
  run, `rec` 0.76 ms (reference) / 0.20 ms (control); per-draw `rec` 2.50 µs
  (reference) / 0.49 µs (control) against a 3.0 µs target; `recbuild` 23.4 % of
  `rec`; draw order, culling counters and the rendered image unchanged;
  `pass0` inside 0.45 ms at the median.
- **Most of what is left is not the engine.** The ~5× gap between reference and
  control is `-O0` plus the validation layer intercepting every recorded
  command. New numbers are recorded on the control and quoted with the
  reference measured in the same session; never compare across configurations.
- **The merged scene is per-mesh work now** (0.70 of 0.76 ms is `recbuild`),
  and the distinct-geometry workload is dominated by `recenc` (69 % / 55 %),
  i.e. by draw emission, not by culling or sorting.
- **The CPU recorder is still the wall.** `pass0` is 0.09–0.26 ms at N=1000
  against `rec` 0.76–2.50 ms, and the GPU timer moves in ~0.1 ms steps, so it
  is an order-of-magnitude signal within one configuration.

**Deferred workstreams, with their measured verdicts.**

| Item | Trigger | Measured | Decision |
| ---- | ------- | -------- | -------- |
| Parallel command recording | per-view `rec` > ≈15 % of the frame CPU budget on XR stereo | 1000 distinct meshes cost 0.49 ms of `rec` in the control, ≈4 % of a 90 Hz frame per view, ≈9 % for two | keep serial; the XR stereo per-view split is still the only missing input |
| Timeline semaphores | a concrete ordering need (transfer queue, async compute, measured fence stalls) | `wait` 0.01–0.30 ms, no `renderwait`, one submission per frame | keep binary fences |
| Bindless / descriptor indexing | `ds` grows with the material count on real content | `ds` = 1 per draw run at both N and both workloads | keep per-material sets |
| GPU-driven multi-draw (#179) | distinct N=1000 still above 3.0 µs `rec` per draw **or** a 50 % 120 Hz budget below the scene's draw count, with `recenc` dominating | 2.28 µs/draw reference, 0.30 µs control; ≈1830 and ≈13 900 draws inside 4.17 ms; `recenc` 69 % / 55 % | trigger did not fire (two of three conditions fail); stays a design note |

**Deferred designs.** Each is ready to implement if its trigger fires; the
guiding rule is feature-gated with the current path as fallback, never assumed.

- *Parallel command recording.* Requires per-recording-thread `VkCommandPool`s
  (pools are externally synchronized) and one scratch set per view slot, which
  the per-view `DrawListScratch` already provides. `drawFrame` records views on
  workers when `renderableViews.size() > 1`, joined before submission (the queue
  stays single-threaded), behind an opt-in. `recordCommandBuffer` must become
  read-only: no `Renderer` state writes, `RessourceManager::sync()` hoisted out
  of the parallel section, per-draw stats accumulated locally and merged after
  the join. Secondary command buffers are not required to record on separate
  threads; concurrent primary recording is legal.
- *Timeline semaphores.* Query `VkPhysicalDeviceTimelineSemaphoreFeatures`,
  chain it into the existing `pNext` feature list, and replace
  `Frame::_inFlight` with a semaphore plus a monotonic value; slot reuse and
  the XR end-of-frame wait become `vkWaitSemaphores(value)`. Use
  `VkTimelineSemaphoreSubmitInfo` with `vkQueueSubmit` to keep the Vulkan 1.1
  floor. Binary semaphores stay for acquire/present (WSI interop). The follow-on
  that makes it worth doing is a transfer queue for uploads, which removes the
  flush-before-record coupling.
- *Bindless / descriptor indexing.* Query `VkPhysicalDeviceDescriptorIndexing`
  and enable it only when opted in. Scaffolding is a large `UPDATE_AFTER_BIND`
  pool, a sampled-image array for albedo/normal/metal-rough/font atlas and a
  per-draw material index in the per-frame SSBO, with material → slot resolved
  once per item by the draw-list builder. Removal uses partially-bound
  semantics. Needs an opt-in shader variant, so the descriptor layout and the
  shader contract are approved together.
- *GPU-driven multi-draw (#179).* Three candidates remain in the issue:
  a geometry arena with `VK_EXT_multi_draw`, bindless vertex pulling, and static
  mesh baking. Reopening it needs the measured trigger above, not a code change.

**Caveats.** `rec` is CPU-bound and load-sensitive (2.7 ms and 14.1 ms at
N=100/N=1000 were seen at load average ~11), so record on an idle host and
compare runs from one session. Validation and `-O0` are not separable in the
current build matrix (`enableValidationLayers` is `#ifdef NDEBUG`). `draws`
reads N+1 when the engine registers its debug ray on the first mouse-motion
event. Culling is static pipeline state (`VK_CULL_MODE_BACK_BIT`,
`VK_FRONT_FACE_COUNTER_CLOCKWISE`), with `EVAN_CULL_MODE=none|back|front` for
A/B runs and `CullMode::None` per material as the double-sided escape hatch.

---

## Cross-references

- Per-entity logging and the GPU-mesh recreation churn live in `guillaume` —
  see [`PERFORMANCE_AUDIT_GUILLAUME.md`](PERFORMANCE_AUDIT_GUILLAUME.md).
- The logger and `RessourceProvider` that `evan` calls into live in `utility` —
  see [`PERFORMANCE_AUDIT_UTILITY.md`](PERFORMANCE_AUDIT_UTILITY.md).
- The application wrapper that drives `evan::Engine` is `xider` —
  see [`PERFORMANCE_AUDIT_XIDER.md`](PERFORMANCE_AUDIT_XIDER.md).
