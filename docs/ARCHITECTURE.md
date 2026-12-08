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
  material can sample it. See [DESIGN_OFFSCREEN.md](./DESIGN_OFFSCREEN.md).
- **Debug renderer** is optional (`BUILD_DEBUG_RENDERER`) and lives outside the
  engine: the application feeds it input events and it draws unit primitives
  placed by per-object transforms through the public `Engine` API. The engine
  input path contains no debug drawing.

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
