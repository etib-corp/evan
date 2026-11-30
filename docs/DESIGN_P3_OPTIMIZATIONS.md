# Design: P3 optimizations — data-oriented storage, frame-build scratch and advanced Vulkan features

Status: partially implemented (WS1–WS3 landed; WS4–WS6 measured on the
2026-10-29 PoC, re-measured after the 2026-11-19 optimizations with a
validation-off control, and kept deferred — see §4 and §9)
Scope: evan (`Renderer`, `RenderObject`, `GPUMesh`, `Frame`, `DeviceContext`/
`ADeviceBackend`, `TransferManager`); guillaume/xider only through the
unchanged public `Engine` API (plus opt-in shader artifacts for the bindless
item)
Satisfies: the P3 roadmap of `docs/PERFORMANCE_AUDIT_EVAN.md` (issue #120)
Depends on: v2026.1.4 — the P0/P1/P2 work landed (per-view command buffers,
instance transforms, staging-ring uploads, version-cached resource sync,
pipeline cache, multiview, culling / sorted / instanced / indirect draws) and
the P2-02 instrumentation (PR #157, `docs/DESIGN_INSTRUMENTATION.md`) is
merged. The gated workstreams (§3.4–§3.6) unlock once the audit's N=100/1000
PoC runs on a target workload.

## 1. Goals / non-goals

**Goals**

- Remove the remaining **steady-state heap traffic in the frame-build path**:
  the per-view draw-list and frustum vectors, the `getMeshes()` flatten vector
  (built 2–3 times per frame today), and the per-frame helper vectors in
  `drawFrame`.
- Replace the `std::map<size_t, std::shared_ptr<RenderObject>>` registry with
  a **dense, cache-friendly slot map** (O(1) lookup, linear iteration, stable
  handles) **without changing the public `Engine` API**.
- Fix the remaining **by-value getters**.
- Make the three “advanced Vulkan” items (parallel recording, timeline
  semaphores, bindless) **decision-ready**, each behind an explicit trigger
  from the P2-02 measurements — designed now, implemented when the data says
  so.
- Every workstream lands independently, preserves current behavior, and is
  verifiable with the existing test suites plus the instrumentation.

**Non-goals**

- **No new third-party dependency** (VMA or similar). Any pooling stays
  in-repo and minimal — or is not built at all (see §3.2 notes).
- **No public API/ABI break in this issue.** `RenderObject`/`GPUMesh`
  ownership stays `shared_ptr` for now; migrating to values/`unique_ptr`
  changes public headers and guillaume-facing accessors, so it is staged as a
  follow-up with human approval (AGENTS.md).
- **No mandatory shader-contract change.** Bindless (§3.6) is opt-in; the
  current descriptor layout remains the default.
- **No Vulkan minimum-version bump.** Timeline semaphores and descriptor
  indexing are device-feature-gated with the current paths as fallback.
- No speculative implementation of the gated items before the PoC gate (§4).

## 2. Current state (verified at v2026.1.4)

Two of the audit’s premises are already stale: the `Scene` class no longer
exists (#99) — the object registry lives in `Renderer::_objects` — and the
`materialBound` correctness bug is fixed (the record path tracks the bound
descriptor set per draw range and resolves each item once; see the audit’s
“done” note). What remains of P3:

| # | P3 item | Audit premise | State at v2026.1.4 | Remaining work |
| - | ------- | ------------- | ------------------ | -------------- |
| 1 | Object pools / arenas | staging buffer + device memory alloc/free per add; `vkQueueWaitIdle` per upload; `std::map` node insert | Uploads are batched through the `TransferManager` staging ring (async, one fence per batch, no per-copy queue drain); `sync()` is version-cached; object persistence removed most add/remove churn | One `vkCreateBuffer` + `vkAllocateMemory` pair per vertex and index buffer of every `GPUMesh` (`ADeviceBackend::createBuffer`); heap `RenderObject`/`GPUMesh` + the deep-copied `std::map<uint32_t, Mesh>` argument built per add/update (`Engine::createObject`); per-frame transient vectors (WS1) |
| 2 | SoA / pointer-heavy storage | `shared_ptr<GPUMesh>` maps, AoS | Transforms already reach the GPU through the per-view instance buffer (P2.2) | `std::map<size_t, shared_ptr<RenderObject>>` registry; `vector<shared_ptr<GPUMesh>>` per object; `getMeshes()` flatten-by-value (WS1/WS2) |
| 3 | By-value getters | `getPipelineLayer()`, `getUniformBuffers()` | `getDescriptorSets()` already returns `const&` | `getPipelineLayer()` returns `std::string` by value; `getUniformBuffers()` returns `const std::vector<VkBuffer>` by value and rebuilds it per call (WS3) |
| 4 | Parallel recording | single-threaded, shared command buffer | Per-view primary command buffers can be recorded independently (P2.1/P0.3); the inter-eye serialization is gone | Recording is still serial on the caller thread from one shared `VkCommandPool` (`DeviceContext`); no per-thread pools; no secondary buffers (WS4) |
| 5 | Timeline semaphores | none | Binary `VkFence` per frame slot (`Frame::_inFlight`) + binary semaphores for acquire/present; device feature chains enable only multiview | Entirely open (WS5) |
| 6 | Bindless / descriptor indexing | per-material descriptor sets | One descriptor set per material per frame-in-flight (`GPUMaterial`, pool `materialCount × MAX_FRAMES_IN_FLIGHT`); UBO dynamic + 4 sampler bindings | Entirely open (WS6) |

Also resolved since the audit (no longer in scope): P0.1 logging, P0.2 sleep,
geometry sharing / instanced merge (WS1b, §3.1a),
P0.3 fence waits (single end-of-frame wait; desktop pipelined), P0.4 `sync()`
caching, P1.3–P1.7, P2.1–P2.4. Still open elsewhere: P2.5 (`_pipelines`
`std::map` → flat array) and uniform/instance buffer pooling per `GPUMesh`
(§8, open questions).

Measurement prerequisite: the P2-02 instrumentation landed in v2026.1.4
(PR #157): `EVAN_STATS` / `EVAN_STATS_INTERVAL` / `EVAN_STATS_GPU`,
`Renderer::getStats()` and the `docs/PROFILING.md` runbook. What remains is
running the audit’s N=100/1000 PoC on the target workloads; the gates in §4
consume those results.

## 3. Workstreams

Roughly in the issue’s priority order; WS3/WS1/WS2 are ungated (internal, low
risk), WS4–WS6 are trigger-gated.

### 3.1 WS1 — Frame-build scratch reuse (start here)

**Current.** Per frame, steady-state scene: `recordCommandBuffer` allocates a
fresh `std::vector<DrawItem>` (≈200 B/item with the per-item `glm::mat4`) and
a frustum vector per command buffer; `drawFrame` allocates the
`renderableViews`, `acquiredImage` and (multiview) `views` vectors; and
`getMeshes()` builds a by-value `vector<shared_ptr<GPUMesh>>` each of its 2–3
calls per frame.

**Proposal.**

1. A reusable draw scratch owned by the `Renderer`: a small implementation
   struct, defined in `Renderer.cpp` and held in `Renderer.hpp` behind a
   forward declaration + `std::unique_ptr` (so `DrawItem` stays out of the
   public headers). It contains one `std::vector<DrawItem>` and one
   `std::vector<Frustum>` **per view slot** (`MAX_SWAPCHAINS`), plus one
   mesh-pointer list. `clear()` keeps capacity: zero allocations once warmed
   up.
2. Flatten once per frame: `drawFrame` fills the scratch mesh list
   (`std::vector<GPUMesh *>` — no `shared_ptr` copies) and
   `recordCommandBuffer` receives it as a parameter (a `std::span`, like the
   existing `views` parameter). The registry keeps the objects alive for the
   frame’s duration.
3. Replace the `drawFrame` helper vectors with fixed `std::array`s sized
   `MAX_SWAPCHAINS` / `MAX_MULTIVIEW_VIEWS`.

**Why per view slot:** WS4 then has one scratch per recorder with no
cross-thread sharing, and the reuse pattern is visible and testable.

**Acceptance.** `EVAN_STATS` record phase not worse; draw stats identical; no
behavior change; validation clean. Renderer is never copied (verify at
implementation — adding the `unique_ptr` member deletes the implicit copy).

Estimate 1–2 days. Risk low. No approval needed.

### 3.1a WS1b — Geometry sharing and shader-gated instanced merge (landed)

**Current (before).** Every `RenderObject` built its own `GPUMesh` per mesh, so
N objects made from the same source mesh allocated N vertex/index buffer pairs
and uploaded the same bytes N times. The buffers have distinct handles, so the
run merge in `recordCommandBuffer` (pipeline + material + vertex buffer + index
buffer) can never fire: N identical cubes stay N draws.

**Implemented.**

1. **Content-keyed geometry cache.** `GeometryCache` (owned by `DeviceContext`)
   maps a 64-bit hash of the vertex attributes, the index data, both counts and
   the material ID to a `std::weak_ptr<GPUMesh>`. A hit locks the pointer and
   re-verifies the counts, the material and a second independent fingerprint;
   a miss builds the mesh once. Expired entries are pruned on insertion, so the
   cache never keeps buffers alive.
2. **Creation goes through it.** `RenderObject` builds its meshes with
   `DeviceContext::getGeometryCache().acquire(...)`. The public `GPUMesh` and
   `RenderObject` surfaces are unchanged.
3. **Copy-on-write for updates.** `RenderObject::updateMeshes` detaches a mesh
   whose `use_count() > 1` (private `GPUMesh`, shared one untouched) and drops
   the cache entry of a mesh it rewrites in place. `Engine::updateDebugRay`
   goes through `updateMeshes` for the same reason.
4. **Per-object transforms.** The renderer reads the model matrix from the
   `RenderObject` (`DrawListScratch::transforms`) instead of the mesh: one
   `GPUMesh` may serve several objects, each at its own transform.
5. **Shader capability gate.** `GPUShader::declaresInstanceInputs()` scans the
   SPIR-V module once at construction for `Input` variables at locations 3–6
   (the four `vec4` columns of the per-instance matrix). The renderer merges a
   run only when the bound shader declares all four, so `default.vert` and
   `text.vert` scenes are never merged. `Renderer::setInstancingEnabled` stays
   the application switch and now defaults to on.

**Why.** At N=1000 the draw count was the only term that scaled (≈5.4 µs per
recorded draw). Removing the buffer identity that blocked the merge turns 1000
draws into 1 and, measured in [`POC_RESULTS_P3.md`](POC_RESULTS_P3.md) §8,
reduces `rec` by 1.45× on the Debug build and to 0.25 ms on Release, and the
startup `mesh_churn` from +1000 to +1.

**Approval.** No signature changes, but `DeviceContext`, `RenderObject` and
`GPUShader` each gain a member, which changes their class layout (AGENTS.md).
`GPUMesh`'s public surface is untouched.

### 3.1b WS1c — Draw-list build and per-draw recording (landed)

**Current (before).** With geometry shared, the draw count stops falling, so
the only remaining lever is the per-item work in the draw-list build and the
per-draw work in the encode loop. Both were visible in `rec` but not separable
from it, and the "many distinct meshes" case — real content, and the
benchmark's per-draw variant — had no workload at all: sharing one `GPUMesh`
made the draw count collapse before the per-draw cost could be measured.

**Implemented.**

1. **Measurement split.** `rec` is reported as `recbuild` (frustum setup,
   culling, material resolution, sort-key finalization, sort) and `recenc`
   (instance-matrix pass, state binds, draw emission), in `FrameStats`, in the
   `evan stats:` line and in `scripts/run-poc.sh` (which also prints the
   `recbuild`/`rec` share and `rec` per mesh).
2. **Per-draw workload.** `EVAN_POC_UNIQUE_MESHES=1` perturbs one vertex per
   cube in both PoC examples, so the geometry cache cannot share content and
   the scene keeps one draw per mesh. `scripts/run-poc.sh --unique-meshes`
   runs it.
3. **Material cache.** `MaterialDrawState` holds pipeline, pipeline layout,
   blend mode, descriptor set per frame slot and the instance-input
   capability. It is stored in a flat vector indexed by material ID for the
   dense provider range and in a small map for material variants, whose IDs
   start at `RessourceManager::kFirstMaterialVariantID`, so an id never
   forces an array of that size. Both are invalidated by the new
   `RessourceManager::getMaterialGeneration()`, which moves on every
   synchronization pass that touches materials, on material-variant creation
   and on cleanup. N lookups per view become M per material change.
4. **World bounds once per frame.** `drawFrame` transforms each mesh's local
   bounds, centre and radius into `DrawListScratch::worldBounds`; every view
   only tests them. Culling stays conservative across covered views.
5. **Cheap sort.** Keys live in a parallel array, an index array is sorted, and
   the draw list is permuted once into recording order. The run length of every
   draw is resolved during that permutation, so the encode loop walks run heads
   instead of comparing four batch fields per item.
6. **Encode loop.** Instance matrices are written in one contiguous pass over
   the recording order; the instance buffer and its offset, the dynamic UBO
   offset and the pipeline layout are hoisted out of the per-item loop (the
   layout follows the pipeline, so it no longer takes part in the state
   comparison).

**Why.** At N=1000 with 1000 draws, `rec` drops from 6.3–6.4 µs to 2.3 µs
per draw, `recbuild` stays at ~25 % of `rec`, and the mergeable workload's
`rec` drops from 4.75–5.10 ms to 0.61 ms with the draw count, the culling
counters and the sorted draw order unchanged. Measurements in
[`POC_RESULTS_P3.md`](POC_RESULTS_P3.md) §9.

**Approval.** No public signature changes; `RessourceManager` gains one
getter and one member (class layout) and `FrameStats` gains two `PhaseStats`.

### 3.2 WS2 — Dense object registry

**Current.** `Renderer::_objects` is a `std::map<size_t, shared_ptr<RenderObject>>`
(`Renderer.hpp`): O(log N) lookup, one heap node per object, pointer chase
per entry.

**Proposal.** Replace it with an `ObjectRegistry` slot map:

- `std::vector<Slot>`; `Slot { uint32_t generation; std::shared_ptr<RenderObject> object; }`;
  free list of vacant indices.
- The public handle stays an opaque `size_t`: pack `(generation << 32) | index`.
  Removing bumps the generation, so a stale handle fails lookup instead of
  aliasing a newer object (the audit’s “stable indices” requirement).
- `add` amortized O(1); `remove` O(1) + generation bump; `get` O(1);
  iteration is a linear scan over contiguous storage.
- `Renderer::addObject/updateObject/removeObject/getObject` keep their
  signatures; `Engine`’s public verbs are untouched.
- The registry is a standalone header-only template
  (`headers/evan/ObjectRegistry.hpp`) unit-testable without a Vulkan device,
  following the `frameSlotCount` precedent.

**Notes.**

- `RenderObject::_meshes` (`vector<shared_ptr<GPUMesh>>`) stays this cycle:
  WS1 already removes its per-frame cost (no more flatten copies). Migrating
  it to values/`unique_ptr` changes a public header plus the accessor shape
  consumed by guillaume — follow-up issue, human approval.
- Iteration order changes only where slots are reused; the draw sort is a
  total order (`DrawSortKey::sequence`), so visuals stay deterministic.
- The `std::map<uint32_t, Mesh>` deep copy per add/update in
  `Engine::createObject` is adjacent churn; a `std::vector`/span parameter is
  a small optional extra in this PR.

**Acceptance.** New registry unit tests (add/remove/reuse, stale handle,
iteration order, stress); existing `test_render_object`/`test_engine` green.

Estimate 2–3 days. Risk low. No API change. No approval needed.

### 3.3 WS3 — Getter cleanup

- `RenderObject::getPipelineLayer()` → return `const std::string &`
  (no in-repo callers; source-compatible for normal call sites).
- `Renderer::getUniformBuffers()` → cache the handle vector (frames are
  fixed after construction) and return `const std::vector<VkBuffer> &`,
  removing the rebuilt-on-call copy. Call sites (`GPUMaterial` descriptor
  writes) use the result immediately; no lifetime concern.
- Sweep the headers for other `const T getX() const` by-value returns (the
  top-level `const` blocks moves for nothing) and fix them in the same PR;
  list them in the PR description.

**Acceptance.** Builds and existing tests; no consumer changes.

Estimate ≤1 day. Risk low. Can ride along with WS1.

### 3.4 WS4 — Parallel command recording (trigger-gated)

**Trigger.** The P2-02 `recordView` phase exceeds ≈15% of the frame CPU
budget on the target XR workload, or a profile shows recording blocking frame
pacing. Desktop is single-view (no benefit); stereo is two views, so the
ceiling is one view’s record time absent a second recorder.

**Design (when triggered).**

1. Prerequisite: WS1 per-view scratch; per-view instance/indirect slots
   already exist.
2. **Per-thread command pools:** `DeviceContext` grows a small pool set (one
   `VkCommandPool` per recording thread — Vk pools are externally
   synchronized). Each view’s primary buffer is allocated from the pool of
   the thread that records it.
3. `drawFrame` records views on worker threads when
   `renderableViews.size() > 1`, behind an opt-in (`RenderSettings` setter
   following the `EVAN_MULTIVIEW=auto|on|off` pattern). Submissions stay on
   the calling thread after a join (queue is externally synchronized).
4. **Thread-safety contract** for `recordCommandBuffer`: reads only (no
   Renderer state writes), scratch indexed by view slot,
   `_ressourceManager->sync()` hoisted before the parallel section, per-draw
   stats accumulated locally and merged after the join. `EVAN_DEBUG_DRAW_LOG`
   stays serial-gated (the `utility` logger’s thread safety is unproven).

**Secondary command buffers are not required** to record views on separate
threads (concurrent primary recording is legal). They only become interesting
for pre-recorded static subpasses later — explicitly out of scope here.

**Acceptance.** Draw stats identical serial vs parallel; validation clean;
`record` phase drops as expected.

Estimate 3–5 days. Risk medium (shared-state audit). Not this cycle unless
the trigger fires.

### 3.5 WS5 — Timeline semaphores (trigger-gated enabler)

**Trigger.** A concrete ordering need: moving uploads to a transfer queue,
async compute, or measured `inFlightWait`/`renderWait` stalls that a finer
wait would remove. Swapping the fence for its own sake buys nothing today —
P0.3 already collapsed the per-eye waits into one end-of-frame wait.

**Design (when triggered).**

1. **Capability:** `ADeviceBackend::supportsTimelineSemaphore()` via a
   `VkPhysicalDeviceTimelineSemaphoreFeatures` query (core in 1.2,
   `VK_KHR_timeline_semaphore` on 1.1). Both backends already thread a pNext
   feature chain for multiview; timeline joins it. The current fence path
   stays as the fallback — the feature is never assumed.
2. Replace `Frame::_inFlight` with a timeline semaphore + a monotonic submit
   value; slot reuse waits `vkWaitSemaphores(value)`; the OpenXR end-of-frame
   wait likewise. Implementation uses `VkTimelineSemaphoreSubmitInfo` with
   `vkQueueSubmit` to keep the Vulkan 1.1 floor (`vkQueueSubmit2` not
   required).
3. Binary semaphores stay for acquire/present (WSI/runtime interop — not
   replaceable).
4. **Follow-on patch:** `TransferManager` batches signal/await timeline
   values; uploads move to a dedicated transfer queue, removing the
   `flush()`-before-record coupling in `drawFrame`.

**Acceptance.** Fallback path covered by unit tests (feature absent → fence
path); runtime smoke on macOS/MoltenVK and Linux (verify timeline support on
the macOS path at implementation time); the transfer-queue follow-on is
measured separately.

Estimate 2–4 days for the base swap, plus the follow-on. Risk medium.

### 3.6 WS6 — Bindless / descriptor indexing (trigger-gated, last)

**Trigger.** Descriptor binds measurably matter (materials ≫ pipelines on
real content, or hundreds of materials making pool sizing/creation a visible
cost). The draw sort keeps the cost at one bind per material run per view
today, so this is expected to stay the last item.

**Design (when triggered).**

1. **Capability:** `VkPhysicalDeviceDescriptorIndexingFeatures` (core 1.2,
   `VK_EXT_descriptor_indexing` on 1.1); query and enable only when opted in.
   The current descriptor model stays the default.
2. **Engine scaffolding:** a bindless heap (large pool,
   `UPDATE_AFTER_BIND`), a sampled-image array for albedo/normal/metal-rough/
   font atlas, and per-draw material indices carried in the per-frame SSBO
   (or extended push constants). The draw-list builder resolves material →
   slot once per item.
3. **Shader contract:** an opt-in bindless variant of the default/mesh/text
   shaders (sources live in `examples/*/shaders/src/`); external apps keep
   the current binding model.
4. **Lifetime rules:** descriptors are update-after-bind; removal uses
   partially-bound semantics.

**Acceptance.** Bindless and default pipelines render identically on the
sample scenes; the `descriptorBinds` counter drops to ~0 after the first
bind; the supported-device matrix is documented.

Estimate 1–2 weeks. Risk high (shader ecosystem, vendor divergence). Needs
approval (shader contract + descriptor layout).

## 4. Sequencing, triggers and PoC gate

Order: **WS3 → WS1 → WS2** (ungated, internal) → **WS4 / WS5 / WS6** on their
triggers.

Gate decision: run the audit’s N=100/1000 PoC on the now-merged
instrumentation (v2026.1.4) with `EVAN_STATS` (and `EVAN_STATS_GPU` where
supported), plus a RenderDoc capture for the GPU side — the
`docs/PROFILING.md` runbook describes the procedure. It has been run for the
desktop single-view build (results and decisions below); the XR stereo run
that WS4 needs is still missing. The trigger table:

| Workstream | Trigger metric (P2-02) | Proposed threshold | If not met |
| ---------- | ---------------------- | ------------------ | ---------- |
| WS4 parallel recording | `recordView` per-view CPU time on XR stereo | > ≈15% of frame CPU budget | keep serial; revisit with more views |
| WS5 timeline semaphores | `inFlightWait` + `renderWait`, or a planned transfer-queue/async-compute feature | any concrete ordering need | keep binary fence; it is sufficient |
| WS6 bindless | `descriptorBinds` per frame vs. material count; pool sizing pressure | binds scale with materials on real content | keep per-material sets; revisit on material growth |

Optional supporting evidence: a `benchmarks/` micro-benchmark for the
registry (WS2) comparing `std::map` vs slot-map iteration at N=1k/10k — cheap
to add with the existing Google Benchmark setup.

### PoC results (macOS / MoltenVK, 2026-10-29)

Harness: `scripts/run-poc.sh` on `examples/GLFW-macos-poc` with
`EVAN_POC_MESHES=N` (one shared local-space cube mesh, one `Primitive` per
object, placed on a grid through `Engine::setObjectTransform`) and
`EVAN_POC_FRAMES` for a reproducible run, `EVAN_STATS=1
EVAN_STATS_INTERVAL=60`. Warm-up windows are dropped, the counters are divided
by the window's `frames=` value (they are window sums, the `cpu_ms`/`gpu_ms`
phases are already averages) and windows that still show mesh churn are
skipped. Full record, per-window values and the environment:
[`POC_RESULTS_P3.md`](POC_RESULTS_P3.md).

Machine: Apple M3, macOS 27.2 (26B123), MoltenVK from Vulkan SDK 1.4.304.1,
debug build with `VK_LAYER_KHRONOS_validation` active (clean run, no `VUID`).
Window 800×600, default MSAA, one view. One representative run, five
steady-state windows per N:

| N | rec (ms) | submit (ms) | wait (ms) | ubo (ms) | pres (ms) | gpu pass0 (ms) | draws calls | pso | ds | mesh_churn | uploadwaits |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 100 | 0.98 | 7.00 | 0.02 | 0.01 | 0.03 | 0.17 | 101 | 1 | 1 | +0/-0 | 0 |
| 1000 | 5.80 | 2.24 | 0.02 | 0.01 | 0.02 | 0.62 | 1000 | 1 | 1 | +0/-0 | 0 |

Spread over three runs of the fixed build: `rec` 0.87–0.98 ms at N=100 and
5.80–6.23 ms at N=1000, `gpu pass0` 0.17–0.47 ms and 0.33–0.62 ms, `submit`
6.8–7.1 ms and 0.4–2.2 ms, `wait` ≤0.22 ms everywhere. `submit` is the only
unstable phase (MoltenVK queue/present blocking); the GPU pass timer is coarse
(~0.1 ms steps), so `pass0` is an order-of-magnitude signal.

Reading:

- `rec` scales with the object count (5.9× for 10× N, ≈5.8 µs per recorded
  draw at N=1000): single-threaded command recording is the desktop CPU cost
  that grows with the scene.
- `wait` stays at 0.02 ms, `renderwait` does not exist on GLFW, and one
  submission covers the frame: nothing waits on the GPU.
- `pso` = `ds` = 1 per frame at both N — one material, one pipeline, one bind
  per run.
- Steady state is clean: `mesh_churn +0/-0`, `uploadwaits=0`.
- Startup allocated one `GPUMesh` per object (two device allocations each),
  which is why N=1000 took a moment to start. This is the state the table
  above measures; WS1b (§3.1a) changed it to one `GPUMesh` for the whole
  scene and re-recorded the workload in
  [`POC_RESULTS_P3.md`](POC_RESULTS_P3.md) §8 (draws 1000 → 1, startup
  `mesh_churn` +1000 → +1).
- `draws calls` reads N+1 when the pointer enters the window before the
  measurement: the engine registers a debug ray mesh on the first
  mouse-motion event.

Decision against the trigger table (superseded by the post-optimization
record below):

| Workstream | Measured on this run | Decision |
| ---------- | -------------------- | -------- |
| WS4 parallel recording | desktop single view, no per-view `rec` split; `rec` grows linearly with the draw count (0.98 → 5.80 ms for 10× N) | **keep serial** — the trigger wants XR stereo per-view `rec` > ~15 % of the 90 Hz budget (≈1.7 ms); re-run the harness on the OpenXR build |
| WS5 timeline semaphores | `wait` 0.02 ms (≤1 % of the frame), no `renderwait`, one submission per frame | **keep binary fence** — no ordering need is visible |
| WS6 bindless | `ds` = 1 per frame at both N (one material, one bind per run) | **keep per-material sets** — binds do not scale with the object count, and this scene has a single material |

Caveats: `rec` is CPU-bound and inflates several-fold on a busy host (2.7 ms
and 14.1 ms at N=100/N=1000 were observed at load average ~11), so record on
an idle machine and compare runs from the same session; the desktop
single-view build cannot answer WS4 by construction;
back-face culling is static pipeline state
(`VK_CULL_MODE_BACK_BIT` with `VK_FRONT_FACE_COUNTER_CLOCKWISE`) and is on by
default, with a per-material `CullMode::None` escape hatch for double-sided
content (see §9).

### Post-optimization results (macOS / MoltenVK, 2026-11-19)

The gate above was taken before the changes it triggered (§3.1a geometry
sharing, §3.1b draw-list and per-draw work) and before #177 settled culling.
The same harness was re-run afterwards, with a control build next to the
reference so the engine's own recording cost is separable from the validation
layer the reference enables. Full record, per-run spread and caveats:
[`POC_RESULTS_P3.md`](POC_RESULTS_P3.md) §10.

Reference = Debug with `VK_LAYER_KHRONOS_validation`; control = Release, no
validation layer; before = `82ee737` (main before #175), Debug with
validation. Medians of five interleaved runs, five steady-state windows each,
Apple M3, macOS 27.2.1, 800×600, one view:

| Workload | N | build | `rec` (ms) | `rec`/draw (µs) | `recbuild` (ms) | `recenc` (ms) | `draws` | `inst` | `pso` | `ds` | `pass0` (ms) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| shared (#175) | 100 | before | 1.62 | 16.2 per mesh | – | – | 100 | 0 | 1 | 1 | 0.13 |
| shared | 100 | after | 0.25 | 2.5 per mesh | 0.14 | 0.04 | 1 | 1 | 1 | 1 | 0.08 |
| shared | 1000 | before | 5.95 | 5.95 per mesh | – | – | 1000 | 0 | 1 | 1 | 0.23 |
| shared | 1000 | after | 0.76 | 0.76 per mesh | 0.70 | 0.02 | 1 | 1 | 1 | 1 | 0.09 |
| distinct (#176) | 100 | before | 1.62 | 16.2 | – | – | 100 | 0 | 1 | 1 | 0.13 |
| distinct | 100 | after | 0.71 | 7.1 | 0.16 | 0.46 | 100 | 0 | 1 | 1 | 0.13 |
| distinct | 1000 | before | 5.95 | 5.95 | – | – | 1000 | 0 | 1 | 1 | 0.23 |
| distinct | 1000 | after | 2.50 | 2.50 | 0.59 | 1.72 | 1000 | 0 | 1 | 1 | 0.26 |
| shared | 1000 | control | 0.20 | 0.20 per mesh | 0.17 | 0.01 | 1 | 1 | 1 | 1 | 0.11 |
| distinct | 1000 | control | 0.49 | 0.49 | 0.17 | 0.28 | 1000 | 0 | 1 | 1 | 0.74 |

The host ran at load average 3.2–7.7, not the <1 of the record above; the
before build re-measures at 5.92–6.17 ms for N=1000 against 5.80 ms, so the
ratios transfer and the absolutes are load-inflated. `pass0` is only
comparable inside one configuration (the control ran last in each round and
the GPU timer is coarse).

Reading:

- **The per-draw target is met.** 2.50 µs per draw at N=1000 with 1000
  distinct meshes in the reference configuration, 0.49 µs in the control,
  against a target of 3.0 µs from the 5.36 µs it was set on — and the
  pre-optimization build re-measures at 5.95 µs in the same session.
- **Most of what is left is not the engine.** The 2.0 ms gap between 2.50
  and 0.49 ms is the `-O0` build plus validation-layer interception of every
  recorded command; the control measures the recorder itself.
- **The merged scene is per-mesh work now.** 0.76 ms for 1000 meshes, of
  which 0.70 ms is `recbuild` and 0.02 ms the single draw.
- **#179's trigger did not fire.** `recenc` dominates the distinct-geometry
  workload (1.72 of 2.50 ms, 69 %; 0.28 of 0.49 ms, 58 % in the control), as
  the issue anticipated, but the per-draw cost is inside 3.0 µs and 50 % of a
  120 Hz frame (4.17 ms) holds 1667 draws in the reference configuration and
  ≈8500 in the control, both above the workload's 1000. GPU-driven multi-draw
  stays a design note. Re-checked on 2026-11-30 (v2026.4.14) with the same
  harness: 2.28 µs/draw in the reference and 0.30 µs in the control, ≈1830
  and ≈13 900 draws inside the 4.17 ms budget — unchanged verdict
  ([`POC_RESULTS_P3.md`](POC_RESULTS_P3.md) §11).

Decision against the trigger table, refreshed:

| Workstream | Measured on this run | Decision |
| ---------- | -------------------- | -------- |
| WS4 parallel recording | 1000 distinct meshes cost 0.49 ms of `rec` in the control — ≈4 % of a 90 Hz frame per view, ≈9 % for two — and 2.50 ms in the reference, where the validation layer dominates | **keep serial** — the engine cost is inside the ≈15 % per-view threshold even before a per-view split; the XR stereo run is still the only configuration that closes the trigger |
| WS5 timeline semaphores | `wait` 0.01–0.30 ms, no `renderwait`, one submission per frame | **keep binary fence** — no ordering need is visible |
| WS6 bindless | `ds` = 1 per run at both N and on both workloads, independent of the draw count | **keep per-material sets** — binds scale with neither objects nor draw runs |

**Which configuration future numbers use.** Record and quote new numbers on
the control build (Release, validation off): that is the engine's cost. Keep
the Debug/validation reference as a same-session baseline while §9 is the
comparison point, because the two differ by ~5× on `rec`; a number without its
configuration is not comparable.

## 5. File-by-file change map

Ungated (this cycle, when approved):

| File | WS | Change |
| ---- | -- | ------ |
| `headers/evan/Renderer.hpp` | WS1–WS3 | scratch member (forward-declared struct + `unique_ptr`); cached uniform-buffer vector; `getUniformBuffers()` const&; registry member |
| `sources/Renderer.cpp` | WS1, WS2 | scratch struct + reuse; flatten once per frame; `recordCommandBuffer` mesh-list parameter; `std::array` helpers; removed `getMeshes()` by-value; registry call sites and flatten via `forEach()` |
| `headers/evan/RenderObject.hpp`, `sources/RenderObject.cpp` | WS3 | `getPipelineLayer()` const& |
| `headers/evan/ObjectRegistry.hpp` (new) | WS2 | slot map, header-only template, pure logic |
| `tests/CMakeLists.txt` | WS2 | new test registration |
| `tests/sources/test_object_registry.cpp` (new) | WS2 | registry unit tests |

Gated (own PRs when triggered): `DeviceContext` (per-thread pools, WS4),
`ADeviceBackend` + `glfw/DesktopBackend` + `openxr/XrDeviceBackend`
(feature queries, WS5/WS6), `Frame` (timeline values, WS5),
`TransferManager` (timeline batches, WS5 follow-on), `examples/*/shaders`
(bindless variant, WS6).

AGENTS.md checklist applies per PR: build one platform/backend combo, `ctest`,
`clang-format`, docs/tests in sync, CHANGELOG for visible behavior.

## 6. Test plan

- **WS1:** no behavior change — guarded by the existing suites plus identical
  draw stats (`EVAN_DEBUG_DRAW_LOG` aggregate) before/after; a unit check
  that the scratch keeps capacity across two record calls (pure CPU, no
  device needed if the scratch type is exposed to tests).
- **WS2:** dedicated unit tests (following `test_frame_slots.cpp`
  conventions — pure logic, no device): add/remove/reuse, stale-handle
  rejection, generation bump, dense iteration order, stress loop; existing
  `test_engine`/`test_render_object` unchanged.
- **WS3:** compile + existing tests; no new tests required.
- **WS4:** draw stats identical serial vs parallel; validation layer run;
  race check with a repeated-run harness; only after the trigger.
- **WS5:** fallback-path tests for the feature gate; runtime smoke; only
  after the trigger.
- **WS6:** render-compare bindless vs default on sample scenes; counter
  assertions; only after the trigger.

## 7. Risks and mitigations

- **Cross-cutting reach.** The issue anticipated kernel/ECS/guillaume
  involvement; at v2026.1.3 the scope is much smaller: the registry and the
  frame-build path are `Renderer`-internal, and guillaume/xider only see the
  unchanged `Engine` API. The one consumer-visible change (WS6 shaders) is
  opt-in.
- **Ownership/ABI changes.** Removing `shared_ptr` from `RenderObject`/
  `GPUMesh` storage is deliberately deferred (§3.2); it needs human approval
  and a guillaume/xider migration plan before it can be scheduled.
- **Overlap with prior refactors.** The issue warned about conflicts with
  P1-02/P2-01; both have landed, and WS1/WS2 are designed on top of their
  results (per-view buffers, instance transforms), not beside them.
- **Thread-safety (WS4).** Mitigated by the per-view-slot scratch design, the
  explicit read-only recording contract, and keeping the feature opt-in until
  proven.
- **Feature-gate divergence (WS5/WS6).** Mitigated by device queries with
  fallbacks, never assuming support; macOS/MoltenVK behavior is verified
  before enabling anything by default.
- **Measurement dependency.** The instrumentation is merged (v2026.1.4); the
  gates now wait only for the PoC runs. Until then the gated items stay
  unimplemented — which is the intended default.

## 8. Open questions (maintainer decisions)

1. Is the `shared_ptr` ownership migration (values/`unique_ptr`, true SoA
   `RenderObject[]`) explicitly out of scope for #120? (This proposal says
   yes: stage it as its own issue with approval.)
2. WS4 opt-in surface: environment variable only, `RenderSettings` setter, or
   both? (Proposal: both, following the `EVAN_MULTIVIEW` precedent.)
3. WS6 long-term direction: keep the classic descriptor model as the
   permanent default (bindless as opt-in), or plan a migration once the
   sample shaders are ported? (Proposal: opt-in permanently for now.)
4. Should the per-`GPUMesh` `vkAllocateMemory` loop (§2 row 1) be pooled via
   a minimal in-repo block allocator, or is that too invasive for the actual
   add/update rates? (Proposal: measure first — `meshCreations`/
   `meshDestructions` counters — then decide; not part of WS1–WS3.)
5. P2.5 (`_pipelines` map → flat array) is adjacent to WS2 work; include it
   in the same cycle or keep it separate as planned?

## 9. Implementation status

- **WS3 — getters: implemented (2026-10-16).**
  `RenderObject::getPipelineLayer()` returns `const std::string &`;
  `Renderer::getUniformBuffers()` returns a reference to a handle list cached
  at construction. The sweep found no other by-value getters.
- **WS1 — frame scratch: implemented (2026-10-16).** `DrawListScratch`
  (defined in `Renderer.cpp`, forward-declared in `Renderer.hpp`) owns one
  draw list and one frustum list per view slot, the flattened mesh list (raw
  `GPUMesh *`, no `shared_ptr` copies) and the multiview view list;
  `recordCommandBuffer` takes the mesh list as a `std::span` parameter and
  `drawFrame` uses fixed arrays for its helper buffers instead of vectors.
  The by-value `Renderer::getMeshes()` helper was removed. Validation:
  355/355 unit tests; macOS GLFW smoke run with `EVAN_STATS` (the macOS
  example registers no meshes — the mesh-populated example is Linux-only —
  so only the empty-draw-list path was exercised at runtime here).
- **WS1c — draw-list build and per-draw recording: implemented
  (2026-11-13).** `rec` split into `recbuild`/`recenc`; per-draw workload
  (`EVAN_POC_UNIQUE_MESHES`) in both PoC examples and
  `run-poc.sh --unique-meshes`; material cache keyed by
  `RessourceManager::getMaterialGeneration()`; world bounds transformed once
  per object per frame; index-array sort with the run length resolved during
  the permutation; contiguous instance-matrix pass and hoisted per-view
  handles. Validation: 388/388 unit tests, PoC runs on both workloads
  (`POC_RESULTS_P3.md` §9), draw order compared item by item against the
  previous renderer.
- **WS2 — dense registry: implemented (2026-10-16).** `evan::ObjectRegistry<T>`
  (`headers/evan/ObjectRegistry.hpp`, header-only) replaces the
  `std::map<size_t, std::shared_ptr<RenderObject>>` registry: packed
  `(generation << 32) | index` handles, O(1) resolution, amortized O(1)
  add/remove with slot recycling, linear `forEach()` iteration for the
  per-frame flatten, and stale-handle rejection. The renderer's five
  registry call sites and the `drawFrame` flatten use it; `_nextObjectID`
  is gone. Validation: 9 new `ObjectRegistryTest` unit tests (reuse,
  stale-handle rejection, iteration order, 10k-op stress) plus the full
  suite (364/364).
- **PoC harness: added (2026-10-29).** The dedicated
  `examples/GLFW-macos-poc` / `examples/GLFW-linux-poc` examples gained the
  `EVAN_POC_MESHES` / `EVAN_POC_FRAMES` knobs and the missing `shaders/`
  assets (the mesh shader now consumes the per-instance model matrix, so
  transformed meshes are actually drawn), and `scripts/run-poc.sh` runs the
  N=100/1000 workload and reports the trigger-table fields. First results and
  the keep-or-defer decision are recorded in §4.
- **Robustness fixes (2026-10-29), found while running the PoC.** The
  desktop swapchain image never captured its logical device, so
  `DesktopSwapchainImage::cleanup()` returned early: the swapchain, its image
  views, framebuffers and color/depth resources outlived `vkDestroyDevice`
  and MoltenVK's presentation callbacks then touched a destroyed device,
  which aborted the process on exit. The device is now captured at
  construction (and `destroy()` falls back to its argument), the render pass
  handle is reset, the pipeline no longer declares `VK_DYNAMIC_STATE_CULL_MODE`
  (a Vulkan 1.3 / `VK_EXT_extended_dynamic_state` state that was never set;
  culling is now static `VK_CULL_MODE_BACK_BIT` with
  `VK_FRONT_FACE_COUNTER_CLOCKWISE`, see the face-culling entry below), the
  descriptor pool is created with
  `VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT` so `GPUMaterial` may
  free its sets, and `Engine::setObjectTransform()` returns `false` for an
  unknown object instead of dereferencing null. Validation runs are clean and
  `run-poc.sh` finishes with no aborts. The `Renderer.cpp` part of this list
  (static `VK_CULL_MODE_NONE` at the time, no
  `VK_DYNAMIC_STATE_CULL_MODE`, pool free flag) was dropped by the #170 merge
  and re-applied on 2026-10-31; the cull mode itself was settled to
  `VK_CULL_MODE_BACK_BIT` on 2026-11-17 (see the face-culling entry below).
  The build now reports zero validation errors at N=100.
- **Face-culling policy: implemented (2026-11-17).** `RenderSettings::cullMode`
  (`CullMode { None, Back, Front }`, default `Back`) is applied at Renderer
  construction and baked into every pipeline as static rasterization state,
  so `VK_DYNAMIC_STATE_CULL_MODE` and its undefined-at-draw VUID are gone; the
  only dynamic states left are viewport and scissor. The winding was settled
  from the actual projection rather than assumed: `ViewF` flips Y for Vulkan
  NDC, that flip cancels the framebuffer's Y-down convention, and the
  counter-clockwise outside-facing winding used by the sample geometry is
  therefore front-facing with `VK_FRONT_FACE_COUNTER_CLOCKWISE`
  (`TestRenderSettings.SampleCubeOutwardWindingIsFrontFacing` reproduces the
  projection and the sample cube). `Renderer::setMaterialCullMode()` and
  `Engine::setMaterialCullMode()` are the per-material escape hatch for
  double-sided content and are keyed by material ID, so they survive a
  RessourceManager refresh; pipelines exist for all three cull modes.
  `EVAN_CULL_MODE=none|back|front` overrides the setting for A/B runs.
  Validation on macOS/MoltenVK: the N=1000 cube grid renders identically
  with `none` and `back` (483 differing bytes out of 7.68 M in a full-window
  capture, i.e. cursor/timing noise), the `EVAN_POC_QUAD=1` single-sided quad
  appears with the `CullMode::None` override and disappears without it, the
  `culled` mesh counter stays 0, and validation reports no VUIDs (only the
  pre-existing `WARNING-Shader-OutputNotConsumed` performance messages).
  `pass0` at N=1000 is 0.27 ms with `back` and 0.23 ms with `none` in the
  final 8-window run (repeated 4-window runs ranged 0.28–0.51 ms vs
  0.23–0.49 ms), so the `≤ 0.45 ms` acceptance holds but the delta stays
  inside the GPU timer's noise: the cubes are ~13 px and the CPU records
  draws ~10× more expensively than the GPU executes them, so the removed
  double-sided fill is the win that #175's collapsed draw count makes visible,
  not a CPU win.
- **WS4–WS6: not started, kept deferred by the 2026-10-29 PoC (§4).** The
  desktop run triggers none of the three: WS4 stays serial (its trigger needs
  an XR stereo per-view `rec`), WS5 stays on binary fences (`wait` 0.02 ms,
  one submission per frame), WS6 stays per-material (`ds` = 1 per frame at
  both N). Reopening one of them requires the measurement named in the
  trigger table, not a code change. Re-measured on 2026-11-19 after WS1b,
  WS1c and the culling policy ([`POC_RESULTS_P3.md`](POC_RESULTS_P3.md) §10):
  the validation-off control records 1000 distinct meshes in 0.49 ms
  (0.49 µs per draw) and the merged scene in 0.20 ms, so WS4's per-view cost
  is ≈4 % of a 90 Hz frame — inside its threshold — WS5 still has no ordering
  need and WS6's `ds` is still 1 per draw run. The decisions stand with
  positive evidence; the XR stereo per-view split remains the only missing
  input.
