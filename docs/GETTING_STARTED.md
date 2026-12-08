# Getting Started

This tutorial walks you from an empty project to a working Evan setup. It
assumes you have already [built the library](../README.md#building).

> **macOS:** the Vulkan SDK can be replaced with the Homebrew Vulkan loader and
> MoltenVK. See [macOS (Homebrew)](../README.md#macos-homebrew) for the install
> and configure commands.

## 1. Select a backend and platform

Evan requires exactly one backend (`BUILD_FOR_OPENXR`, `BUILD_FOR_GLFW` or
`BUILD_FOR_ANDROID_SURFACE`) and one platform (`BUILD_FOR_ANDROID`,
`BUILD_FOR_LINUX`, `BUILD_FOR_WINDOWS`, or `BUILD_FOR_MACOS`). On Android, use
`BUILD_FOR_OPENXR` for an XR session or `BUILD_FOR_ANDROID_SURFACE` to present
to an `ANativeWindow`; `BUILD_FOR_ANDROID_SURFACE` requires
`BUILD_FOR_ANDROID`.

```sh
cmake -S . -B build -DBUILD_FOR_GLFW=ON -DBUILD_FOR_LINUX=ON
cmake --build build
```

## 2. Create a platform implementation

Evan delegates platform-specific behavior to a `Platform` implementation. For a
desktop GLFW build, use the provided desktop platform; for XR, use the OpenXR
platform; for an Android window, use `evan::AndroidNativePlatform` when
`android_native_app_glue` already drives the application, or
`evan::AndroidSurfacePlatform` when the application owns its own looper.

## 3. Create an engine

The `evan::Engine` receives the platform and prepares Vulkan resources. It also
accepts optional `evan::RenderSettings`: multisampling is disabled by default,
and the sample count is baked into the swapchain render pass, so it can only be
chosen at construction time.

```cpp
#include <evan/Engine.hpp>

// Construct the engine with a platform implementation.
evan::RenderSettings settings;

// Opt back into multisampling when the extra edge quality is worth the
// bandwidth; the default renders at a single sample and resolves nothing.
settings.msaaSamples = VK_SAMPLE_COUNT_4_BIT;

evan::Engine engine(ressourceProvider, platform, settings);
```

## 4. Add renderable content

Add renderable objects (meshes, primitives, models, or text) through the
`Engine`:

```cpp
#include <evan/Engine.hpp>
```

Each `add*()` call registers a render object in the engine and returns its
object ID, which can later be passed to `removeObject()`.

## 5. Run the frame loop

The engine drives the frame loop: it polls events, updates state, records
commands, and presents the image.

## 6. Optional: debug visualisation

When the library is built with `BUILD_DEBUG_RENDERER` (the default), the
optional `evan::DebugRenderer` draws debug rays, lines and boxes. It lives
outside the engine: feed it the events the application already receives and
give it the view the frame will use.

```cpp
#include <evan/DebugRenderer.hpp>

evan::DebugRenderer debug(engine);

engine.setEventCallback(
    [&debug](std::shared_ptr<utility::event::Event> &event) {
        debug.onEvent(event);
    });

while (!platform->shouldClose()) {
    engine.update();
    debug.beginFrame(engine.getView());
    engine.render();
    engine.pollEvents();
    debug.endFrame();
}
```

`beginFrame()` must run after `Engine::update()` and before `Engine::render()`
so the cursor ray uses the view of the frame being drawn. Disabling it at
runtime (`debug.setEnabled(false)`) removes every primitive. The samples do
not repeat this wiring: `evan::examples::runMainLoop()` owns the renderer and
guards it with `EVAN_HAS_DEBUG_RENDERER`, so the examples also build when the
option is off.

## Next steps

- Run [`examples/debug`](../examples/debug) for a complete
  debug-renderer walkthrough (box, lines, static ray, cursor ray and the
  runtime toggle).
- Read [How Evan Works](HOW_EVAN_WORKS.md) for the frame lifecycle.
- Browse the [API reference](https://etib-corp.github.io/evan).
