# Evan examples

Runnable samples that show how to use the Evan engine. One directory per
example, never per platform: every example is a single, platform-agnostic
source tree compiled for the platform of the build.

```text
examples/
├── common/      shared support: platform bootstrap, main loop, assets
├── base/        one cube, the smallest complete application
├── debug/       optional DebugRenderer walkthrough
├── poc/         P3 proof-of-concept workload (docs/DESIGN_P3_OPTIMIZATIONS.md)
├── stress/      stress harness (docs/STRESS_TESTING.md)
├── xr-linux/    minimal OpenXR application on a Linux desktop
└── xr-android/  full OpenXR Android application (Gradle/NDK)
```

`docs/DESIGN_EXAMPLES.md` explains why the layout looks like this and what an
example may depend on.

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
drives the loop itself because it needs the handle to toggle. See
[`docs/DESIGN_DEBUG_RENDERER.md`](../docs/DESIGN_DEBUG_RENDERER.md) for the
design.

## poc

The P3 proof-of-concept workload used to fill the trigger table of
`docs/DESIGN_P3_OPTIMIZATIONS.md` §4. Every knob defaults to `0`, which leaves
an empty scene:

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
