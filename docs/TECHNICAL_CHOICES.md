# Evan Technical Choices

## Language

Evan is written in C++20 to keep the engine portable while still giving direct
control over memory, performance, and platform integration.

## Graphics Stack

- Vulkan is the primary rendering API.
- GLSL is used for shader sources.
- GLM provides math helpers for transforms and matrices.
- stb is used for lightweight asset and image support.

### Vulkan floor and feature gating

The engine targets Vulkan 1.0 and treats anything above it as an opt-in
capability: multiview, descriptor indexing and timeline semaphores are queried
at device creation and never assumed, and every gated feature keeps the current
path as a fallback. A feature that cannot be verified is reported as absent.
Device-level features that the shader contract depends on (the `MultiView`
SPIR-V capability behind `gl_ViewIndex`) are enabled whenever the device offers
them, on desktop and XR alike.

Switches that exist for A/B measurement follow one shape: an environment
variable with `auto|on|off` or `0|1` semantics, parsed once through a
function-static lambda (`EVAN_MULTIVIEW`, `EVAN_MSAA`, `EVAN_CULL_MODE`,
`EVAN_STATS`, `EVAN_DEBUG_*`). `on` fails loudly when the configuration cannot
be built instead of silently falling back.

## Submission and Synchronization

- `MAX_FRAMES_IN_FLIGHT` frame slots, each with its own command buffers,
  semaphores, fence, uniform/instance/indirect buffers and (when enabled) GPU
  timestamp queries.
- Binary fences, not timeline semaphores. A timeline semaphore was designed and
  measured, and kept deferred: there is no ordering need to serve today, the
  XR path already collapsed to one end-of-frame wait, and `wait` stays at a
  fraction of a millisecond.
- One queue submission per view; in multiview, one submission for both eyes.
  The in-flight fence rides the last submission of the frame slot.
- CPU-side resources that a submitted command buffer may still reference are
  handed to `DeferredDeletionQueue` rather than released. The queue releases
  them once every slot has completed a frame after the update, descriptors
  before the textures they bind.
- Pipeline compilation is cached on disk (`VkPipelineCache`, persisted across
  runs) instead of being rebuilt per launch.

## Data Layout and Frame Build

The steady-state frame must not allocate. Choices that enforce it:

- **Reusable per-view scratch.** `DrawListScratch` (per view slot) owns the draw
  list, the frustum list, the flattened raw-`GPUMesh *` list and the multiview
  view list. `clear()` keeps capacity, so a warmed-up frame allocates nothing;
  the by-value `getMeshes()` flatten is gone.
- **Dense registry, stable handles.** `ObjectRegistry` replaces the `std::map`
  registry: contiguous storage, O(1) lookup, generation-checked handles.
- **Material cache.** Pipeline, layout, blend mode, descriptor set per slot and
  the instance-input capability are resolved once per material and invalidated
  by a generation counter, so draws no longer re-run several lookups each.
- **One bounds transform per object per frame.** World-space bounds are
  computed once; each view only tests them.
- **Cheap sort.** A `uint32_t` index array is sorted over a parallel key array
  and the draw list is permuted once into recording order, with run lengths
  resolved during the permutation.
- **Shader-gated merging.** A run of draws is merged only when the bound vertex
  shader declares the per-instance model matrix (checked once on the SPIR-V
  module), so a shader that ignores instance inputs is never merged.

The measured effect and the remaining limits are in
[PERFORMANCE_AUDIT_EVAN.md](PERFORMANCE_AUDIT_EVAN.md#p3-results-measured).

## Persistence and Configuration

- The pipeline cache path is resolved by `evan::resolvePipelineCachePath()` from
  the provider writable root, with the platform cache root as the last
  fallback; `EVAN_PIPELINE_CACHE_DIR` overrides the directory and
  `EVAN_PIPELINE_CACHE_DISABLE` turns persistence off. The file name and
  sub-directory are engine policy, not application policy.
- All cache byte I/O goes through `utility::SystemIO`, including the atomic
  write, so storage that is not a plain OS file (Android assets, sandboxes) can
  be supported without engine changes.
- `IPlatform` answers one OS-level question, `getCacheRoot()`, and nothing about
  the cache.

## Platform Strategy

- OpenXR is used for XR targets.
- GLFW is used for desktop windowing and input.
- Android-specific Vulkan and OpenXR paths are kept separate from desktop
  builds.
- Platform classes are concrete per OS: `MacOsDesktopPlatform`,
  `LinuxDesktopPlatform`, `WindowsDesktopPlatform`, `LinuxXrPlatform`,
  `AndroidXrPlatform`. They own windowing/surface/instance details and the
  writable cache root, and nothing else.

## Build Model

Evan is configured by the workspace root CMake project. The engine is compiled
with one backend and one platform selected so the resulting binary stays
explicit and predictable. Source lists are explicit (no `file(GLOB)`), so the
installed target and the test set are reproducible.

The optional `DebugRenderer` is a separate module behind `BUILD_DEBUG_RENDERER`
(default `ON`) and the public define `EVAN_HAS_DEBUG_RENDERER`. It is built only
on the public `Engine` API, so the engine carries no debug state, no debug
include and no runtime cost when the module is off; only a `friend`
declaration for the one capability query it needs.

## Measurement

- Instrumentation is opt-in (`EVAN_STATS`) and reports one aggregated record per
  interval, never per mesh or per draw: per-item logging would recreate the
  cost it is meant to measure.
- Numbers are quoted with their configuration. The **reference** is a Debug
  build with `VK_LAYER_KHRONOS_validation` active; the **control** is Release
  with the layer off, which isolates the engine's own cost. A number without
  its configuration is not comparable.
- PoC and stress workloads are engine examples driven by scripts
  (`scripts/run-poc.sh`, `scripts/run-stress.sh`) so a run is one command and
  the raw windows stay reviewable.

## Examples

One directory per example scenario, plus a shared `evan-examples` support
target that owns the platform bootstrap, the main loop and the assets. The
alternative — one directory per `(example, platform)` pair — was rejected
because it duplicated the loop and the assets and had already drifted; a
preprocessor chain inside each example was rejected because it puts build-matrix
knowledge in the simplest possible sample. The support target keeps the
platform difference expressed once, in CMake, where the platform is already a
validated option. See [examples/README.md](../examples/README.md).
