# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2026.4.28] - 2026-12-08

## [2026.4.29] - 2026-12-11

## [2026.4.30] - 2026-12-11

## [Unreleased]

### Added

- `BUILD_FOR_ANDROID_SURFACE`: an Android native window backend that presents
  to an `ANativeWindow` with `VK_KHR_android_surface`, alongside the existing
  OpenXR Android path.
- `IWindowSurfacePlatform`, `WindowSurfaceBackend` and the
  `WindowSwapchainContext`/`WindowSwapchainImage` classes shared by the GLFW
  and Android window backends.
- OpenXR: the default interaction profile candidates now start with the Meta
  Quest Touch Plus profile (`/interaction_profiles/meta/touch_plus_controller`
  and its `XR_META_touch_controller_plus` spelling), before Oculus Touch, so
  Quest 3 controllers get the right bindings without an application override.
- `AndroidNativePlatform`: an `IPlatform` over `android_native_app_glue` that
  applies the `APP_CMD_*` lifecycle commands to its `AndroidAppState`, pumps
  the application looper from `pollEvents()` and links no OpenXR symbol.
  `AndroidSurfacePlatform` remains for applications that own their looper.

### Fixed

- Configuring `BUILD_FOR_ANDROID` with `BUILD_FOR_GLFW` is now rejected
  instead of producing a build with no platform implementation.
- AR-106: the AR preference set through `Engine::setAREnabled()` now survives
  an Android pause/resume. The OpenXR backend remembers the last accepted
  request, restores it after `xrBeginSession()` and on the first poll after a
  resume, and stops passthrough before `xrEndSession()` so no passthrough call
  runs while the session is down. The engine now reads the real AR state from
  the platform instead of keeping its own mirror.

## [2026.1.0] - 2026-09-26

## [2026.1.1] - 2026-10-01

## [2026.1.2] - 2026-10-08

## [2026.1.3] - 2026-10-15

## [2026.1.4] - 2026-10-16

## [2026.2.0] - 2026-10-22

## [2026.2.1] - 2026-10-29

## [2026.2.2] - 2026-10-29

## [2026.2.3] - 2026-10-29

## [2026.2.4] - 2026-10-29

## [2026.3.0] - 2026-10-29

## [2026.4.0] - 2026-10-29

## [2026.4.1] - 2026-10-29

## [2026.4.2] - 2026-10-29

## [2026.4.3] - 2026-10-31

## [2026.4.4] - 2026-11-05

## [2026.4.5] - 2026-11-06

## [2026.4.6] - 2026-11-06

## [2026.4.7] - 2026-11-13

## [2026.4.8] - 2026-11-16

## [2026.4.9] - 2026-11-16

## [2026.4.10] - 2026-11-17

## [2026.4.11] - 2026-11-18

## [2026.4.12] - 2026-11-19

## [2026.4.13] - 2026-11-19

## [2026.4.14] - 2026-11-30

## [2026.4.15] - 2026-11-30

## [2026.4.16] - 2026-11-30

## [2026.4.17] - 2026-12-03

## [2026.4.18] - 2026-12-04

## [2026.4.19] - 2026-12-04

## [2026.4.20] - 2026-12-05

## [2026.4.21] - 2026-12-05

## [2026.4.22] - 2026-12-05

## [2026.4.23] - 2026-12-06

## [2026.4.24] - 2026-12-06

## [2026.4.25] - 2026-12-07

## [2026.4.26] - 2026-12-08

## [2026.4.27] - 2026-12-08

## [Unreleased]

### Added

- Offscreen render targets (issue #214): `RenderTarget` owns a single-sampled
  color image (`COLOR_ATTACHMENT | SAMPLED`), a depth image, its render pass,
  framebuffer and sampler, and exposes a non-owning `GPUTexture`.
  `Renderer::createRenderTarget()` lazily builds a second pipeline set bound to
  a compatible offscreen render pass, and `Renderer::drawOffscreen()` /
  `Engine::renderOffscreen()` draw the registered scene from an arbitrary
  `ViewF` into the target at the caller's cadence (for example a 10-15 Hz
  second camera) and leave it ready to sample. Works on GLFW and OpenXR
  because the offscreen pass is independent from the swapchain's MSAA and
  multiview view mask. `Engine::createMaterialForRenderTarget()` and
  `Engine::addMeshWithMaterial()` bind the target to a mesh, and
  `Engine::setObjectOffscreenVisible()` keeps the displaying object out of the
  offscreen pass so it cannot sample the image being written. See
  "Offscreen Render Targets" in `docs/ARCHITECTURE.md`.
- Optional `evan::DebugRenderer` (`BUILD_DEBUG_RENDERER`, default `ON`,
  runtime `setEnabled()`): draws debug rays, lines and boxes as unit
  local-space meshes placed by the per-object instance transform, so moving a
  primitive is a matrix write instead of a vertex-buffer update. The engine no
  longer draws the cursor/hand debug ray — `updateDebugRay()`,
  `handleHandMotionEvent()` and the debug object id are removed — and the
  samples feed the renderer from their event callback (guarded by
  `EVAN_HAS_DEBUG_RENDERER`), and `examples/debug` is a runnable
  walkthrough of the box/line/ray API and the runtime toggle.
  `-DBUILD_DEBUG_RENDERER=OFF` removes the module and the public define.
- Geometry sharing and instanced merging (issue #175): objects built from
  identical mesh content (vertices, indices, counts and material) now share
  one `GPUMesh` through a content-keyed cache instead of uploading a copy
  each, and the renderer merges consecutive draws that share geometry,
  pipeline and material into one instanced draw when the vertex shader
  declares the per-instance model matrix (locations 3–6). At N=1000 identical
  cubes this takes `draws` from 1000 to 1, startup `mesh_churn` from
  +1000 to +1 and `rec` from 5.95 ms to 0.76 ms
  ("P3 results" in `docs/PERFORMANCE_AUDIT_EVAN.md`). Shaders without the
  instance input
  (`default.vert`, `text.vert`) are never merged; `Engine::setInstancingEnabled`
  still turns the merge off.
- Per-draw measurement and workload (issue #176): `rec` is split into
  `recbuild` (draw-list build, sort) and `recenc` (state binds, draw emission)
  in `FrameStats` and in the `evan stats:` line, and the PoC examples take
  `EVAN_POC_UNIQUE_MESHES=1` (one distinct mesh per cube, so the draw count
  cannot fall) with `scripts/run-poc.sh --unique-meshes` to drive it. `rec`
  per draw at N=1000 drops from 5.95 µs to 2.50 µs in the reference
  configuration and to 0.49 µs in the validation-off control.
- Face-culling policy (issue #177): `RenderSettings::cullMode`
  (`CullMode { None, Back, Front }`, default `Back`), `Renderer`/
  `Engine::setMaterialCullMode()` for double-sided content and
  `EVAN_CULL_MODE=none|back|front` for A/B runs. Culling is static pipeline
  state with `VK_FRONT_FACE_COUNTER_CLOCKWISE`, the winding settled from the
  projection (`TestRenderSettings.SampleCubeOutwardWindingIsFrontFacing`).
  The PoC examples take `EVAN_POC_QUAD` / `EVAN_POC_QUAD_DOUBLE_SIDED` to
  exercise the per-material `CullMode::None` override.
- `IPlatform`: AR capability surface — `isARSupported()`, `isAREnabled()` and
  `setAREnabled()` — with desktop-safe defaults (`false` / `false` /
  `Error::Unsupported`), so GLFW platforms are gated without per-platform
  changes. OpenXR runtime probing and overrides land with AR-004/AR-005.
- `Engine`: AR capability API forwarding to the platform —
  `Engine::isARSupported()`, `Engine::isAREnabled()` and
  `Engine::setAREnabled()`. The engine mirrors the last successful call, and
  desktop builds report unsupported without side effects.
- OpenXR: per-platform AR instance-extension enablement. `OpenXrOptions` now
  exposes `enableArExtensions` and the `ArFeature` set; Android and Linux
  request only the AR extensions the runtime reports as available and retry
  with the VR-only list if the runtime rejects them.
- OpenXR Android example: declare the Meta passthrough feature
  (`com.oculus.feature.PASSTHROUGH`), enable AR extensions before creating the
  engine, restrict the APK to `arm64-v8a`, and create the demo cube once via
  `createObject`.
- OpenXR AR: clear the projection layer to `RGBA(0,0,0,0)` while AR is enabled
  and submit it with
  `XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT`, so passthrough shows
  through empty areas. Disabling AR restores the opaque background.
- Frame instrumentation, off by default: `EVAN_STATS=1` enables CPU phase
  timers in `Renderer::drawFrame` (upload flush, preprocess, acquire,
  in-flight fence wait, per-view uniform/record/submit, OpenXR end-of-frame
  wait, present, postprocess), per-frame counters (meshes, draw calls,
  pipeline/descriptor binds, `sync()` calls vs skips, `GPUMesh`
  creation/destruction churn, blocking upload waits) and non-blocking GPU
  timestamp queries around each render pass. One aggregated log record is
  emitted every `EVAN_STATS_INTERVAL` frames (default 120); `EVAN_STATS_GPU=0`
  keeps the CPU side without query pools. `Renderer::getStats()` and
  `Engine::getFrameStats()` expose the window for a host-side debug overlay.
  See `docs/PROFILING.md` (instrumentation reference and the RenderDoc,
  Nsight Graphics, Radeon GPU Profiler, validation + performance layers and
  N=100/1000 PoC runbook).
- Engine: implement `utility::Engine::getDeltaTime()` (exposes the existing
  per-frame `_deltaTime`) and the scissor API — `Engine::setScissor()` /
  `clearScissor()` forward to `Renderer`, which applies the clamped rectangle
  through the dynamic Vulkan scissor when recording frames.
- Standard open-source documentation: `CHANGELOG.md`, `CODE_OF_CONDUCT.md`,
  `CONTRIBUTING.md`, `SECURITY.md`, `AUTHORS.md`, and `LICENSE`.
- Packaging & consumability: `install()`/`export()`, a CMake package config
  (`evanConfig.cmake`) for `find_package(evan)`, and CPack rules.
- Benchmark harness (`BUILD_BENCHMARKS`) covering scene object management.
- CI hardening: `ctest` execution, ASan/UBSan and `clang-tidy` jobs, and
  per-platform coverage reporting (GLFW on Linux, macOS and Windows; OpenXR on
  Linux) merged in Codecov.
- Documentation: full README, Getting Started tutorial, architecture diagrams,
  versioning & support policy, and a [Testing & Coverage](docs/TESTING.md)
  guide.
- A runnable `examples/scene_objects` sample.
- `evan::RenderSettings`, passed to the `Engine` constructor, exposes the
  construction-time render configuration: the MSAA sample count and the opaque
  draw ordering.
- Stereo multiview rendering (`VK_KHR_multiview`), enabled automatically when
  the device exposes the feature and the OpenXR runtime accepts a swapchain
  with one array layer per view: both eyes are drawn in one render pass over a
  single layered swapchain, recorded in one command buffer and submitted once.
  `EVAN_MULTIVIEW=auto|on|off` overrides the selection and the existing
  two-pass path stays as the transparent fallback. See "Stereo Rendering
  (Multiview)" in `docs/ARCHITECTURE.md`.

- P3 proof-of-concept harness: the new `examples/GLFW-macos-poc` and
  `examples/GLFW-linux-poc` examples accept `EVAN_POC_MESHES=N` (one shared
  local-space cube mesh, one `Primitive` per object, placed on a grid through
  `Engine::setObjectTransform`) and `EVAN_POC_FRAMES=M` (stop after M frames),
  both off by default, and ship the `shaders/` directory the engine loads.
  The `*-base` examples stay free of the workload. `scripts/run-poc.sh` runs the
  N=100/N=1000 workload with `EVAN_STATS`, drops the warm-up windows and
  reports the fields the WS4–WS6 trigger table needs. Results are recorded
  under "P3 results" in `docs/PERFORMANCE_AUDIT_EVAN.md`.
- The example mesh shader consumes the per-instance model matrix (attributes
  3–6) instead of relying on the always-identity `ubo.model`, so
  `Engine::setObjectTransform` now visibly places geometry. Rebuilt SPIR-V is
  shipped for both GLFW examples.

- Stress harness (issue #173): `examples/GLFW-stress` measures one
  configuration (`--meshes`, `--pipelines`, `--frames`, `--warmup`, batching
  and culling switches, present mode) and prints a machine-readable
  `evan stress:` record with the frame rate, frame-time percentiles and the
  renderer counters. `scripts/run-stress.sh` sweeps it with an exponential +
  binary search and reports, for 120/100/75/60/30/24 fps, the largest mesh
  count and pipeline count that still hold the threshold, plus the
  indicators at each boundary. See `docs/STRESS_TESTING.md`.
- `Engine::addMesh(mesh, material, shader)` now honours its documented
  `shader` argument: `RessourceManager::createMaterialVariant()` binds a
  cached variant of the material (same textures, same alpha mode) to the
  requested pipeline. `Engine::resetFrameStats()` starts a new statistics
  window, so a benchmark can exclude its warm-up frames.
- `EVAN_PRESENT_MODE=fifo|mailbox|immediate|auto` selects the desktop
  swapchain present mode. FIFO stays the default; the uncapped modes are what
  a throughput benchmark needs to measure past the display refresh rate, and
  an unsupported request falls back to FIFO.

### Changed

- The per-view uniform block is now `model` followed by `views[2]` (one
  view/projection pair per eye), selected in the vertex shader with
  `gl_ViewIndex`; the two-pass fallback writes each eye into its own dynamic
  slot. Shader assets must be rebuilt against this layout, and the example
  GLSL sources now live under `examples/GLFW-linux-base/shaders/src` with the
  compiled SPIR-V next to them.

- Replaced `file(GLOB)` with explicit source lists for reproducible builds.
- Multisampling is now opt-in: `DeviceContext` defaults to
  `VK_SAMPLE_COUNT_1_BIT`, a single-sampled desktop swapchain renders straight
  into the swapchain image with no resolve pass, and `RenderSettings::msaaSamples`
  or `DeviceContext::setMsaaSamples()` re-enable 2× or 4×. `EVAN_MSAA=1|2|4`
  overrides both for measurements. The OpenXR context still honors the
  runtime's recommended sample count when the runtime only offers multisampled
  swapchain images.
- Graphics pipelines are split into an opaque and an alpha-blended variant per
  shader, selected from the material's alpha semantics
  (`utility::graphic::Material::getAlphaMode`, overridable per shader with
  `Renderer::setShaderBlendMode`). Blending is disabled for opaque geometry,
  blended draws no longer write depth, opaque draws are ordered front-to-back
  and blended draws back-to-front. This doubles the number of pipelines, which
  the pending `VkPipelineCache` work should absorb.
- `GPUMaterial`/`GPUTexture` now use the public `Texture::type()`/`pixels()`
  accessors instead of accessing protected members.
- Removed the hardcoded 60 FPS sleep in `Engine::updateDeltaTime()`; the loop
  is now paced by the presentation mechanism (vsync on desktop, `xrWaitFrame`
  on OpenXR), with an opt-in `Engine::setTargetFps()` limiter.
- Desktop swapchains now prefer `VK_PRESENT_MODE_FIFO_KHR` (vsync) over
  `VK_PRESENT_MODE_MAILBOX_KHR` so the loop is paced by default.

### Fixed

- Desktop continuous movement no longer fakes `KeyboardEvent`s for held
  WASD/QE/arrow keys (issue #222). Those synthetic key-downs carried no
  modifiers, so the next frame after `Shift`+arrow replaced the real key
  event and collapsed the text selection in UI consumers. The platform now
  publishes a dedicated `evan::MovementEvent`, the engine consumes it for
  camera movement, and keyboard events keep the real modifiers. The stream
  still contains native keys; movement events are not handed to the
  application's event callback.
- `GPUMaterial::update()` freed its descriptor sets three times in a row:
  once unguarded before the new textures were built, once through the guarded
  `freeDescriptorSets()` (a no-op by then), and once unguarded afterwards.
  The last call passed an empty set list to `vkFreeDescriptorSets()`
  (`VUID-vkFreeDescriptorSets-descriptorSetCount-arraylength`: the count must
  be greater than 0), and the first one freed sets while a submitted command
  buffer could still reference them
  (`VUID-vkFreeDescriptorSets-pDescriptorSets-00358`). The update now hands
  the previous sets and textures to the renderer's new
  `DeferredDeletionQueue`, which releases them — sets before the textures they
  bind — once the frames that may reference them have completed.
- Desktop shutdown could abort the process with an uncaught
  `std::system_error: mutex lock failed`. `DesktopSwapchainImage` never
  captured the logical device, so its `cleanup()` returned early and the
  swapchain, image views, framebuffers and color/depth resources outlived
  `vkDestroyDevice`; MoltenVK presentation callbacks then touched the
  destroyed device. The device is captured at construction, `destroy()` falls
  back to its argument, and the render pass handle is reset. Validation runs
  no longer report leaked objects (`VUID-vkDestroyDevice-device-05137`).
- Graphics pipelines declared `VK_DYNAMIC_STATE_CULL_MODE` without enabling
  `VK_EXT_extended_dynamic_state`/Vulkan 1.3 and never called
  `vkCmdSetCullMode`, so the cull state was undefined at draw time
  (`VUID-VkGraphicsPipelineCreateInfo-pDynamicStates-03378`,
  `VUID-vkCmdDrawIndexed-None-07840`). Culling is now static pipeline state;
  back-face culling is enabled with `VK_FRONT_FACE_COUNTER_CLOCKWISE`, the
  winding settled from the projection (see the `RenderSettings::cullMode`
  entry above).
- The descriptor pool is created with
  `VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT`; `GPUMaterial` frees its
  sets individually, which the spec only allows for such a pool
  (`VUID-vkFreeDescriptorSets-descriptorPool-00312`).
- `Engine::setObjectTransform()` returns `false` for an unknown object instead
  of dereferencing a null `RenderObject`.

## [1.0.0] - 2025-08-21

### Added

- Initial release of the Evan rendering and runtime layer.
- Vulkan-based rendering and swapchain management.
- Desktop and XR platform abstractions (OpenXR and GLFW).
- Scene, mesh, shader, and material helpers.
- Optional backend integration for OpenXR or GLFW.
