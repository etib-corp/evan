# Evan examples

Runnable samples that show how to use the Evan engine. One directory per
example, never per platform: every example is a single, platform-agnostic
source tree compiled for the platform of the build.

```text
examples/
├── common/      shared support: platform bootstrap, main loop, assets
├── base/        one cube, the smallest complete application
├── debug/       optional DebugRenderer walkthrough
├── poc/         P3 proof-of-concept workload (docs/PERFORMANCE_AUDIT_EVAN.md)
├── stress/      stress harness (docs/STRESS_TESTING.md)
├── xr-linux/    minimal OpenXR application on a Linux desktop
└── xr-android/  full OpenXR Android application (Gradle/NDK)
```

The samples that call `runMainLoop()` (`base`, `poc`, `xr-linux`) also drive
the optional `evan::DebugRenderer` when it is built: the shared loop owns it,
so the cursor ray works everywhere without each example repeating the wiring.
`debug` and `stress` run their own loop because they need the handle — to
toggle it, or to keep debug draws out of the measurements.

## Building

Configure one platform/backend pair (see `docs/GETTING_STARTED.md`), then
build the examples you need:

```sh
# Replace BUILD_FOR_MACOS with BUILD_FOR_LINUX or BUILD_FOR_WINDOWS on the
# other desktop platforms.
cmake -S . -B build \
  -DBUILD_FOR_GLFW=ON -DBUILD_FOR_MACOS=ON \
  -DBUILD_EXAMPLES=ON
cmake --build build --target base poc stress debug -j
```

Binaries and their assets land next to each other, which is what the engine
expects (`shaders/`, `textures/` are copied from `examples/common/assets`):

```text
build/examples/base/base
build/examples/debug/debug
build/examples/poc/poc
build/examples/stress/stress
```

`debug` is only configured when `BUILD_DEBUG_RENDERER` is on (the default).

## Layout and support contract

A build enables exactly one platform and exactly one backend. The examples
express that difference **once**, in `examples/common/`, instead of once per
`(example, platform)` pair: an example directory contains only `CMakeLists.txt`
and `main.cpp` — no `#if`, no platform header, no assets — and the platform
header and the assets live in `common/`. `common/` is support code, not an
example: nothing there is run directly and none of it is installed.

`headers/evan_examples/Platform.hpp` is the only interface an example sees:

| Symbol | Purpose |
| ------ | ------- |
| `PlatformOptions { title, width, height }` | window requested on desktop; ignored by XR platforms, which own their display |
| `Resources { systemIO, ressourceProvider }` | owns the system IO **and** the provider |
| `createResources(const evan::IPlatform &platform)` | builds both, using the platform cache root as the IO writable root |
| `createPlatform(const PlatformOptions &)` | the platform of the current build |
| `runMainLoop(engine, platform, maxFrames = 0)` | the canonical loop; `maxFrames == 0` runs until the platform closes |

Three rules are contractual:

- **`Resources` owns the IO.** `utility::RessourceProvider` keeps a reference to
  the `SystemIO`, so the IO must outlive the provider. Returning both in one
  struct is what makes that impossible to get wrong in an example.
- **The platform is created first.** `createResources` asks the platform for its
  cache root, which becomes the IO writable root the engine persists the
  pipeline cache under, so `createPlatform` comes before `createResources`.
- **`createPlatform` is selected once, in CMake.**
  `examples/common/CMakeLists.txt` adds exactly one of
  `sources/glfw/*Platform.cpp` or `sources/openxr/LinuxPlatform.cpp`, from
  `BUILD_FOR_GLFW`/`BUILD_FOR_OPENXR` and
  `BUILD_FOR_{MACOS,LINUX,WINDOWS}`. An unsupported combination is a
  configure-time error, not a compile-time surprise.

The asset tree (`shaders/`, their GLSL sources, the committed SPIR-V and
`textures/default_texture.png`) exists once under `examples/common/assets/`;
`evan_add_example_assets(target)` copies it next to the executable after each
link, because the engine resolves `shaders/…` and `textures/…` relative to the
working directory. A new example therefore adds no asset.

## Build matrix

| Configure (`BUILD_EXAMPLES=ON`) | Targets |
| ------------------------------- | ------- |
| `BUILD_FOR_GLFW` + `BUILD_FOR_MACOS` / `_LINUX` / `_WINDOWS` | `base`, `poc`, `stress`, `debug`* |
| `BUILD_FOR_OPENXR` + `BUILD_FOR_LINUX` | `xr-linux` |
| `BUILD_FOR_OPENXR` + `BUILD_FOR_ANDROID` | `xr-android` (forwards to Gradle) |
| `BUILD_FOR_ANDROID_SURFACE` + `BUILD_FOR_ANDROID` | nothing (the platform has no in-tree example yet) |
| `BUILD_DOCS_ONLY` | nothing |

\* `debug` is additionally gated on `BUILD_DEBUG_RENDERER` (default `ON`): it
includes `DebugRenderer.hpp` without a guard, which rejects builds where the
module is absent. The desktop scenarios are gated on `BUILD_FOR_GLFW` because
`stress` takes desktop-only arguments and `poc`/`base` are desktop scenes; XR
content belongs in the XR examples.

## Adding an example

1. Create `examples/<name>/CMakeLists.txt`:

   ```cmake
   add_executable(<name>
       main.cpp
   )

   target_link_libraries(<name> PRIVATE
       evan-examples
   )

   evan_add_example_assets(<name>)
   ```

2. Write `examples/<name>/main.cpp`:

   ```cpp
   #include <evan_examples/Platform.hpp>

   #include <evan/Engine.hpp>

   int main(void)
   {
       auto platform = evan::examples::createPlatform({ "evan <name>", 800, 600 });
       auto resources = evan::examples::createResources(*platform);

       evan::Engine engine(resources.ressourceProvider, platform);

       // …build the scene, call engine.createObject(...)…

       evan::examples::runMainLoop(engine, *platform);
       return 0;
   }
   ```

3. Add `add_subdirectory(<name>)` to the right block of
   `examples/CMakeLists.txt` (desktop block, or a backend-guarded block).
4. Document it in this README.

No platform header, no `#if`, no asset copy. The directory name is the target
and executable name: `build/examples/<name>/<name>` — the scripts rely on that
path.

## base

The smallest complete application: it creates the platform, builds a unit cube
in local space, places it in front of the camera with
`Engine::setObjectTransform`, and runs the update/render/poll loop. Read this
one first.

```sh
./build/examples/base/base
```

## debug

A walkthrough of the optional `evan::DebugRenderer`. It draws one reference
cube and, around it, a debug box, three axis lines and a static ray; moving the
mouse also draws the cursor ray. Press **Space** to toggle the renderer at
runtime. Like the other desktop examples it builds from one platform-agnostic
source, and it is only configured when `BUILD_DEBUG_RENDERER` is on (the
default).

```sh
cmake --build build --target debug -j
./build/examples/debug/debug
```

Move the mouse for the cursor ray; **Space** enables or disables every debug
primitive. Primitives are created once in local space and placed with
`Engine::setObjectTransform()`. Disabling releases the engine objects while
keeping their descriptors, so re-enabling restores them without re-issuing the
draw calls. Unlike `runMainLoop()`, which owns its renderer, this example
drives the loop itself because it needs the handle to toggle.

The renderer is a separate module behind `BUILD_DEBUG_RENDERER` (default `ON`)
exporting the `EVAN_HAS_DEBUG_RENDERER` define; it is built only on the public
`Engine` API, so the engine keeps no debug state and the samples can compile it
out. Primitives are unit geometry stored in local space — one cached mesh per
`(shape, colour)` pair, shared by `GeometryCache` — and placed by a model
matrix, so an update is a transform write and never a buffer upload. Guardrails
are one-time checks (material and shader resolvable, shader declares instance
inputs), and a degenerate ray keeps its previous transform with a rate-limited
warning. The API is in `headers/evan/DebugRenderer.hpp`.

## poc

The P3 proof-of-concept workload used to produce the numbers in
`docs/PERFORMANCE_AUDIT_EVAN.md` (P3 results). Every knob defaults to `0`,
which leaves an empty scene:

| Variable | Default | Meaning |
| -------- | ------- | ------- |
| `EVAN_POC_MESHES` | `0` | Cubes to spawn: one shared local-space mesh, one `Primitive` per object, laid out on a grid in front of the camera with `Engine::setObjectTransform`. |
| `EVAN_POC_UNIQUE_MESHES` | `0` | `1` gives every cube its own geometry (one perturbed vertex), so the geometry cache cannot share one `GPUMesh` and the draw count cannot collapse. This is the per-draw workload: only the per-draw CPU cost matters. |
| `EVAN_POC_QUAD` | `0` | `1` adds one single-sided quad that faces away from the camera. |
| `EVAN_POC_QUAD_DOUBLE_SIDED` | `1` | With `EVAN_POC_QUAD=1`, applies the `CullMode::None` material override so the quad is visible; `0` leaves it under the default back-face culling, so it must disappear. |
| `EVAN_POC_FRAMES` | `0` | Stop after that many frames and exit. |

```sh
cd build/examples/poc
EVAN_STATS=1 EVAN_STATS_INTERVAL=60 \
  EVAN_POC_MESHES=1000 EVAN_POC_FRAMES=420 \
  UTILITY_LOG_LEVEL=info NO_COLOR=1 ./poc
```

`scripts/run-poc.sh` wraps this for N=100 and N=1000, averages the report
windows and writes a markdown table; `--unique-meshes` selects the per-draw
workload. See `docs/PROFILING.md` §6.

## stress

The stress harness behind `scripts/run-stress.sh` and
`docs/STRESS_TESTING.md`. It measures one configuration and prints a
machine-readable `evan stress:` record (frame rate, frame-time percentiles,
draw calls, pipeline/descriptor binds, culling, CPU phases, GPU pass time).
It builds on macOS, Linux and Windows from the same source.

| Flag | Default | Meaning |
| ---- | ------- | ------- |
| `--meshes N` | `1000` | Cubes to spawn: one `GPUMesh` and one draw call each, on a grid fitted to the view. |
| `--pipelines K` | `1` | Distinct pipelines the scene draws through. The harness registers K-1 extra shader modules (copies of the mesh SPIR-V) and cycles the objects over them. |
| `--frames F` | `300` | Measured frames. |
| `--warmup W` | `60` | Warm-up frames, excluded from the record. |
| `--instancing on\|off`, `--indirect on\|off`, `--culling on\|off` | `off`/`off`/`on` | Renderer batching and culling switches. |
| `--present-mode M` | `fifo` | `fifo`, `mailbox`, `immediate` or `auto` (`EVAN_PRESENT_MODE`); uncapped modes are what a throughput benchmark needs. |
| `--csv FILE` | unset | Append one CSV row per run. |

```sh
cd build/examples/stress
NO_COLOR=1 UTILITY_LOG_LEVEL=warning ./stress \
  --meshes 2000 --pipelines 4 --frames 240 --warmup 60 \
  --present-mode mailbox
```

`scripts/run-stress.sh` sweeps this example and solves the mesh and pipeline
limits for a set of frame-rate thresholds; see `docs/STRESS_TESTING.md`.

## xr-linux

A minimal OpenXR application on a Linux desktop. It creates the platform
through the same `evan_examples` bootstrap as the GLFW examples and runs the
engine loop. It requires an OpenXR runtime (e.g. Monado) and a
Vulkan-capable device.

```sh
cmake -S . -B build-openxr \
  -DBUILD_FOR_OPENXR=ON -DBUILD_FOR_LINUX=ON \
  -DBUILD_EXAMPLES=ON
cmake --build build-openxr --target xr-linux -j
./build-openxr/examples/xr-linux/xr-linux
```

## xr-android

A full Android (Gradle/NDK) OpenXR application. It uses `AndroidXrPlatform`
with the native-app-glue lifecycle handling and drives the engine loop. It is
built with Gradle, not the workspace CMake.

```sh
cd examples/xr-android
./gradlew assembleDebug
```

The resulting APK is written to
`app/build/outputs/apk/debug/app-debug.apk` and can be installed on a
headset/device with `adb install`.

## Out of scope

- **Engine-level platform factory.** `evan::createDesktopPlatform(...)` would
  hide the concrete platform classes from applications, but it is a public
  API/ABI decision that belongs to the engine, not to the examples.
- **One XR example across Linux and Android.** The Android application needs
  `native_app_glue`, an `AssetManager` and a JNI entry point, so it keeps its
  own entry point; sharing the scene code would need an engine-level
  abstraction that does not exist yet.
- **Shader compilation.** SPIR-V stays committed next to its GLSL source; the
  engine loads the compiled form.
