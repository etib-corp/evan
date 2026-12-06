# Offscreen render targets

An application sometimes needs the same registered scene rendered from a
second camera pose into a texture rather than into the window: a simulated
vehicle camera, a mirror, a minimap or a UI preview. `RenderTarget` and
`Renderer::drawOffscreen()` / `Engine::renderOffscreen()` provide that without
touching the swapchain.

## What a target owns

A `RenderTarget` owns:

- a single-sampled `R8G8B8A8_UNORM` color image with
  `COLOR_ATTACHMENT | SAMPLED` usage,
- a depth image using the device's supported depth format,
- the matching image views and a framebuffer,
- a render pass that clears the color image and leaves it in
  `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`,
- a clamp-to-edge sampler,
- the command buffer and fence used by the synchronous offscreen draw.

The extent is fixed at construction and clamped to the device's maximum
framebuffer dimensions. To change the resolution, create a new target.

## Rendering

```cpp
auto target = engine.createRenderTarget(256, 256);
if (!target) {
    // offscreen rendering is unavailable
}

utility::graphic::ViewF cameraView(/* pose, fov, 256x256 viewport, ... */);
engine.renderOffscreen(target, cameraView);
```

`renderOffscreen()` draws every registered object that is visible offscreen,
through the same culling, sorting, instancing and indirect paths as
`render()`. It is synchronous: it waits for the frames in flight,
records a single-view command buffer, submits it and waits for its completion.
That makes the API safe to call at a lower cadence (for example 10-15 Hz) and
keeps the target ready to sample afterwards.

## Displaying the target

`RenderTarget::getTexture()` returns a non-owning `GPUTexture` wrapper around
the color image. The engine helper creates a material from it:

```cpp
const uint32_t material =
    engine.createMaterialForRenderTarget("mesh", target);
const size_t quad = engine.addMeshWithMaterial(screenQuad, material);

// The quad samples the target, so it must not be drawn by the offscreen pass
// that fills the target.
engine.setObjectOffscreenVisible(quad, false);
```

The renderer's normal descriptor binding expects
`VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`, which is exactly the layout the
target render pass leaves behind.

## Pipelines and render-pass compatibility

Vulkan pipelines are tied to a render pass. The renderer therefore keeps a
second pipeline set, created lazily on the first `createRenderTarget()`, for a
canonical single-sampled offscreen render pass. Every target creates a
structurally identical render pass through
`RenderTarget::createRenderPassHandle()`, so the offscreen pipelines are
compatible with every target regardless of its extent.

Because the offscreen pass is separate from the swapchain pass, offscreen
rendering is unaffected by MSAA settings and, more importantly, by the
multiview view mask OpenXR uses for stereo. It works unchanged on GLFW and on
OpenXR.

## Synchronization

The offscreen draw reuses the per-frame uniform, instance and material
descriptor resources of the main frame loop. `renderOffscreen()` therefore:

1. flushes pending uploads,
2. waits for every frame slot's in-flight fence, so no GPU work still reads
   those buffers,
3. records and submits the offscreen command buffer with the target's own
   fence, and waits for it,
4. records a memory barrier that makes the color image writes visible to the
   fragment shaders that sample it later.

It must be called from the same thread as `render()`, never during a frame
recording.

## Limitations

- The extent is fixed; recreate the target to resize it.
- The call is synchronous. It is meant for low-frequency secondary views, not
  for a second 90 Hz stereo stream.
- Objects that sample a target must call `setObjectOffscreenVisible(id,
  false)`; otherwise the offscreen pass samples the image it is writing.
- The engine keeps every target it creates alive until engine destruction and
  releases them after the materials that sample them, so dropping the
  application's handle early is safe. Manually destroying a target while a
  material still samples it is not.
- `guillaume`'s `Image` widget still takes a file path. Displaying the target
  in that widget needs a separate change in `etib-corp/guillaume`; evan only
  needs to expose the texture and material id.
