# How Evan Works

Evan runs a platform-driven render loop around a shared engine instance.

## Typical Startup

1. Create the target platform implementation.
2. Construct `evan::Engine` with that platform.
3. Initialize the asset manager when the platform requires it.
4. Enter the application loop and call `update()`, `pollEvents()`, and
	`render()` as needed.

## Runtime Responsibilities

- `pollEvents()` gathers input and platform events.
- `update()` advances application state.
- `render()` records Vulkan commands and presents the current frame.

## Backends

- GLFW is used for desktop windowing and input.
- OpenXR is used for XR-specific platform integration.
- Android uses `AndroidNativePlatform` (driven by `android_native_app_glue`) or
  `AndroidSurfacePlatform` (the application owns the looper) together with
  Vulkan support; XR sessions on Android use `AndroidXrPlatform`.

## Practical Rule

The higher-level application should own the loop, while Evan owns rendering and
platform-specific graphics work.

## Where to read next

- [ARCHITECTURE.md](ARCHITECTURE.md) — module layout, frame lifecycle, the
  object registry, offscreen targets, stereo multiview and cache persistence.
- [TECHNICAL_CHOICES.md](TECHNICAL_CHOICES.md) — why the engine is built this
  way: submission and synchronization, data layout, feature gating.
- [PERFORMANCE_AUDIT_EVAN.md](PERFORMANCE_AUDIT_EVAN.md) — the audit, the
  measured P3 results and the deferred optimizations.
- [PROFILING.md](PROFILING.md) — `EVAN_STATS`, external GPU tools and the PoC
  recipe.
- [examples/README.md](../examples/README.md) — runnable samples and the shared
  bootstrap they use.
