# Evan Architecture

Evan is split into a small set of runtime layers so rendering code, platform
code, and engine content stay separated.

## Module Layout

```mermaid
graph TD
    App[Application] --> Engine[Engine]
    App --> DebugRenderer["DebugRenderer (optional)"]
    DebugRenderer -.->|public API| Engine

    Engine --> Platform[Platform]
    Engine --> Device[DeviceContext]
    Engine --> Swapchain[SwapchainContext]
    Engine --> Renderer[Renderer]

    Renderer --> RenderObject[RenderObject]
    RenderObject --> GPUMesh[GPUMesh]
    Device --> GeometryCache[GeometryCache]
    GeometryCache -.-> GPUMesh
    Renderer --> MaterialManager[RessourceManager]
    MaterialManager --> GPUMaterial[GPUMaterial]
    Renderer --> RenderTarget[RenderTarget]
    RenderTarget -.->|non-owning texture| GPUMaterial

    Platform --> Backend[Backend: OpenXR / GLFW / Android surface]
```

- **Engine** owns the frame loop and coordinates update, draw, and present.
- **Platform** abstracts the target backend (OpenXR, GLFW or Android surface)
  and platform.
- **Device & swapchain** manage Vulkan resources and frame ownership.
- **Renderer** owns the registry of render objects and their GPU meshes, and
  draws them each frame; GPU materials are managed by the `RessourceManager`.
- **Geometry cache** is owned by the device context and hands out one shared
  `GPUMesh` per mesh content and material, so objects built from the same mesh
  share their vertex and index buffers instead of uploading them once each.
- **Render target** is an offscreen color image the renderer can draw the
  registered scene into from an arbitrary view. It owns its depth image,
  render pass and framebuffer, and exposes a non-owning `GPUTexture` so a
  material can sample it. See [Offscreen render targets](#offscreen-render-targets).
- **Debug renderer** is optional (`BUILD_DEBUG_RENDERER`) and lives outside the
  engine: the application feeds it input events and it draws unit primitives
  placed by per-object transforms through the public `Engine` API. The engine
  input path contains no debug drawing. See
  [examples/README.md](../examples/README.md) for the walkthrough and
  `headers/evan/DebugRenderer.hpp` for the API.

## Frame Lifecycle

```mermaid
sequenceDiagram
    participant Engine
    participant Platform
    participant Device as DeviceContext
    participant Renderer

    loop each frame
        Engine->>Platform: poll events
        Engine->>Engine: update state
        Engine->>Renderer: drawFrame(render objects)
        Engine->>Device: record command buffers
        Engine->>Platform: present image
    end
```

`GPUMaterial` replaces its descriptor sets and textures when the CPU-side
material changes. Command buffers already submitted may still reference the
old ones, so `GPUMaterial::update()` hands them to the renderer's
`DeferredDeletionQueue` instead of releasing them immediately. The queue
releases them — descriptor sets before the textures they bind — once every
frame slot has completed a frame after the update, which covers the command
buffer that was in flight on each slot.

## Object Registry and Handles

`Renderer` owns a dense `ObjectRegistry<RenderObject>`
(`headers/evan/ObjectRegistry.hpp`) instead of a `std::map`. A handle is an
opaque `size_t` that packs a generation in the high 32 bits and a slot index in
the low 32 bits:

- `add`/`remove` are amortized O(1) and recycle slots through a free list;
- removing bumps the slot generation, so a stale handle fails lookup instead of
  aliasing a newer object;
- iteration is a linear scan over contiguous storage, which is what the
  per-frame draw-list flatten uses.

The public `Engine` verbs are unchanged; the registry is an implementation
detail behind them.

Three rules keep steady-state animation free of GPU allocation:

- **Identity is stable.** An object registered once keeps its handle: placing
  it goes through `Engine::setObjectTransform()` and changing its content
  through `Engine::updateObject()`, so an animated object is never removed and
  re-added inside the frame loop. The renderer writes the transform into that
  frame's per-object instance buffer, which is why a model matrix and not a
  vertex buffer carries the pose.
- **Geometry is shared, then detached on write.** `GeometryCache` (owned by
  `DeviceContext`) hands out one `GPUMesh` per mesh content and material, so
  identical meshes share their vertex and index buffers. `RenderObject::
  updateMeshes()` detaches a mesh whose `use_count() > 1` before writing into
  it (copy-on-write) and drops the cache entry of a mesh it rewrites in place.
- **Instance data is written at draw time.** `drawFrame` reads each object's
  transform while recording the current frame and writes the instance matrices
  in one contiguous pass over the recording order, into a buffer owned by that
  frame slot. Updates issued during the application's update phase therefore
  land on the next recorded frame and cannot race one that is still in flight.

## Offscreen Render Targets

An application sometimes needs the same registered scene rendered from a
second camera pose into a texture rather than into the window: a simulated
vehicle camera, a mirror, a minimap or a UI preview. `RenderTarget` and
`Renderer::drawOffscreen()` / `Engine::renderOffscreen()` provide that without
touching the swapchain.

**What a target owns.** A single-sampled `R8G8B8A8_UNORM` color image with
`COLOR_ATTACHMENT | SAMPLED` usage, a depth image in the device's supported
format, the matching image views and framebuffer, a render pass that clears the
color image and leaves it in `SHADER_READ_ONLY_OPTIMAL`, a clamp-to-edge
sampler, and the command buffer and fence used by the synchronous draw. The
extent is fixed at construction and clamped to the device's maximum framebuffer
dimensions; resize by creating a new target.

```cpp
auto target = engine.createRenderTarget(256, 256);
if (!target) {
    // offscreen rendering is unavailable
}

utility::graphic::ViewF cameraView(/* pose, fov, 256x256 viewport, ... */);
if (engine.renderOffscreen(target, cameraView) != evan::Error::Ok) {
    // the offscreen pass could not be recorded
}
```

`renderOffscreen()` draws every registered object that is visible offscreen,
through the same culling, sorting, instancing and indirect paths as `render()`.
It is synchronous: it waits for the frames in flight, records a single-view
command buffer, submits it and waits for its completion. That makes it safe to
call at a lower cadence (10-15 Hz) and keeps the target ready to sample.

**Displaying a target.** `RenderTarget::getTexture()` returns a non-owning
`GPUTexture` around the color image, and `Engine::createMaterialForRenderTarget`
turns it into a material:

```cpp
const uint32_t material =
    engine.createMaterialForRenderTarget("mesh", target);
const size_t quad = engine.addMeshWithMaterial(screenQuad, material);

// The quad samples the target, so it must not be drawn by the offscreen pass
// that fills the target.
engine.setObjectOffscreenVisible(quad, false);
```

**Pipelines.** Vulkan pipelines are tied to a render pass, so the renderer
keeps a second pipeline set, created lazily on the first
`createRenderTarget()`, for a canonical single-sampled offscreen render pass.
Every target creates a structurally identical render pass through
`RenderTarget::createRenderPassHandle()`, so those pipelines are compatible
with every target regardless of extent. Because the offscreen pass is separate
from the swapchain pass, offscreen rendering is unaffected by MSAA settings and
by the multiview view mask; it works unchanged on GLFW and OpenXR.

**Synchronization.** The offscreen draw reuses the per-frame uniform, instance
and material descriptor resources of the main loop, so `renderOffscreen()`:

1. flushes pending uploads;
2. waits for every frame slot's in-flight fence, so no GPU work still reads
   those buffers;
3. records and submits the offscreen command buffer with the target's own
   fence, and waits for it;
4. records a memory barrier that makes the color writes visible to the
   fragment shaders that sample it later.

It must be called from the same thread as `render()`, never during a frame
recording.

**Limitations.** The extent is fixed; the call is synchronous and meant for
low-frequency secondary views, not a second 90 Hz stereo stream; objects that
sample a target must call `setObjectOffscreenVisible(id, false)`; the engine
keeps every target alive until engine destruction and releases them after the
materials that sample them, so dropping the application's handle early is safe,
but destroying a target manually while a material still samples it is not;
`guillaume`'s `Image` widget still takes a file path, so displaying a target
there needs a change in `etib-corp/guillaume`.

## Stereo Rendering (Multiview)

When the device and the OpenXR runtime allow it, both eyes are rendered in one
render pass and one submission: a single layered swapchain, one framebuffer,
one command buffer, one queue submission per frame. The per-eye matrices are
selected in the vertex shader through `gl_ViewIndex`. This is **P2.3** of the
audit roadmap.

**Two independent gates.** Multiview is offered only when both pass, and each
gate degrades to a defined fallback:

| Gate | Question | Where it is decided | Exposed as |
| ---- | -------- | ------------------- | ---------- |
| Device | `VkPhysicalDeviceMultiviewFeatures::multiview` (`VK_KHR_multiview` on Vulkan 1.0, `maxMultiviewViewCount >= 2`) | `XrDeviceBackend`/`DesktopBackend` device creation | `ADeviceBackend::supportsMultiview()` |
| Runtime | Does `xrCreateSwapchain` accept `arraySize == viewCount`? | `XrSwapchainContext` construction | `ASwapchainContext::usesMultiview()` |

| Device feature | Layered swapchain | Render path | Shaders |
| -------------- | ----------------- | ----------- | ------- |
| yes | yes | 1 render pass, view mask `0b11`, 1 layered swapchain | `ViewIndex` |
| yes | no | 2 render passes, mask `0`, per-eye swapchains | `ViewIndex` (`ViewIndex` ≡ 0) |
| no | n/a | 2 render passes; `ViewIndex` must not be used (the SPIR-V `MultiView` capability requires the feature) | single-view variant, still future work |

`EVAN_MULTIVIEW=auto|on|off` (default `auto`) overrides the selection, like
`EVAN_MSAA`: `off` forces the two-pass path for testing, `on` requires the
single-pass path and fails loudly if it cannot be built.

**Render pass and attachments.** `ASwapchainContext::createRenderPass` takes a
trailing `viewMask = 0`; a non-zero mask chains a
`VkRenderPassMultiviewCreateInfo` with `pViewMasks = &viewMask` and a matching
correlation mask (both eyes are spatial neighbours, which lets tilers schedule
the layers together), and the mask is `(1u << viewCount) - 1` capped at two.
Layered attachments follow from `arraySize`: `2D_ARRAY` image views with
`layerCount = arraySize`, MSAA color and depth images with `arrayLayers =
arraySize`, and `VkFramebufferCreateInfo::layers = arraySize`. With
`arraySize == 1` every path collapses to the single-layer code. The projection
layer keeps one `XrCompositionLayerProjectionView` per eye; in multiview both
reference the single swapchain with `subImage.imageArrayIndex` set to the view
index.

**Uniform and shader contract.** The dynamic UBO keeps one slot per view, but a
multiview bind must address both eyes from one slot, so the block becomes a
model matrix followed by a two-entry `ViewUniform` array:

```glsl
#extension GL_EXT_multiview : require

struct ViewUniform { mat4 view; mat4 proj; };
layout(set = 0, binding = 0, std140) uniform UBO {
    mat4 model;
    ViewUniform views[2];
} ubo;

void main() {
    // ViewIndex is the current layer in a multiview pass and 0 otherwise.
    ViewUniform view = ubo.views[gl_ViewIndex];
    vec4 world = ubo.model * vec4(inPosition, 1.0);
    gl_Position = view.proj * view.view * world;
}
```

| Mode | Slot written | Content | Dynamic offset | `gl_ViewIndex` |
| ---- | ------------ | ------- | -------------- | -------------- |
| Multiview | slot 0 | `views[0] = eye 0`, `views[1] = eye 1` | `0` | `0` / `1` per layer |
| Fallback | slot `i` | `views[0] = eye i` (`views[1]` unused) | `i * alignedSize` | `0` (spec-guaranteed) |

One GLSL source serves both modes and there is one command-buffer recording
path: no push constants, no second entry point. The GLSL sources live under
`examples/common/assets/shaders/src/` and the committed SPIR-V is rebuilt from
them with `glslc --target-env=vulkan1.0`.

**Renderer.** `drawFrame` branches once on `usesMultiview()`. The multiview
branch acquires the single image, writes both eyes into slot 0, records one
command buffer over the layered framebuffer and submits once with the
in-flight fence; the two-pass branch is the existing per-view loop, untouched.
Both share `recordCommandBuffer`, which keeps a mesh when **any** covered
view's frustum intersects its bounds (conservative, no false culls) and sorts
by the eye midpoint.

## Pipeline Cache Persistence

Compiled pipelines are cached in a blob that survives process restarts, so a
launch does not recompile every pipeline. Three rules define it:

- **The path policy lives in one function.**
  `evan::resolvePipelineCachePath()` (`headers/evan/PipelineCachePath.hpp`)
  applies the environment overrides and then resolves
  `<root>/evan/pipeline.bin`.
- **The resource provider owns the writable root.** `SystemIO` performs all
  byte I/O for the cache through `utility`, including the file creation and the
  atomic write; `PipelineCache` keeps only the Vulkan parts (cache key,
  validation, `vkCreatePipelineCache`/`vkGetPipelineCacheData`) and knows
  nothing about `std::filesystem` or streams.
- **`IPlatform` does not know about the cache.** It answers at most one
  OS-level question, `getCacheRoot()` (macOS `~/Library/Caches`, Linux
  `$XDG_CACHE_HOME` or `~/.cache`, Windows `%LOCALAPPDATA%`, Android
  `Context.getCacheDir()`); the applications use it to build their `SystemIO`.

Path precedence:

1. `EVAN_PIPELINE_CACHE_DISABLE` (non-empty, not `0`) -> empty path, cache kept
   in memory only;
2. `EVAN_PIPELINE_CACHE_DIR` (non-empty) -> `<dir>/evan/pipeline.bin`;
3. provider writable root -> `<root>/evan/pipeline.bin`;
4. platform cache root -> `<root>/evan/pipeline.bin`;
5. otherwise an empty path.

`Engine` resolves the path once and hands it to `DeviceContext` together with
the `utility::SystemIO`. `DeviceContext` persists the blob in its destructor,
and `Engine` destroys the device context before the provider, so the IO the
blob is written through is still alive.

## Instrumentation

`FrameStats` (`headers/evan/FrameStats.hpp`) holds the CPU phase timers, the
per-frame counters and the GPU pass timestamps. It is compiled into every
build but inert unless `EVAN_STATS` is set: the disabled path is one
predictable branch per hook, with no clock reads and no allocation.
`Renderer::getStats()` / `Engine::getFrameStats()` expose the live window for a
host-side overlay, and one aggregated `evan stats:` record is logged per
interval. See [PROFILING.md](PROFILING.md) for the fields, the gates and the
tooling runbook.

## Build Variants

- `BUILD_FOR_GLFW` enables desktop platform support.
- `BUILD_FOR_OPENXR` enables XR support.
- `BUILD_FOR_ANDROID_SURFACE` enables the Android native window backend; it
  requires `BUILD_FOR_ANDROID`.
- Android-specific paths are enabled when the selected platform is Android,
  either through OpenXR or through the native window surface backend.
- The native window backend ships two platforms: `AndroidNativePlatform`,
  which owns the `android_native_app_glue` callback and pumps the looper from
  `pollEvents()`, and `AndroidSurfacePlatform`, which leaves the looper to the
  application and only receives window and shutdown changes.
- `BUILD_DEBUG_RENDERER` (default `ON`) builds the optional `DebugRenderer`
  and defines `EVAN_HAS_DEBUG_RENDERER` for consumers. Turn it off for release
  artifacts; the samples guard their wiring with that macro.

## Design Goal

Keep the engine low-level enough for performance while still exposing a
straightforward application lifecycle to the higher layers.
