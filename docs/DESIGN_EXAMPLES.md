# Examples architecture

Status: implemented (issue #194).
Scope: `examples/` only. No public header, ABI or engine API changes.

This document records why the examples are laid out the way they are, what an
example is allowed to depend on, and what was deliberately left out of scope.

## 1. The problem

Evan supports four platforms and two backends, but a build enables exactly one
platform and exactly one backend (`CMakeLists.txt`, options validated at
configure time). The examples were organised as one directory per
`(example, platform)` pair, so every example existed once per platform:

| Directory | Platform | Relation to the others |
| --- | --- | --- |
| `GLFW-macos-base` | macOS | 47-line `main`, empty scene |
| `GLFW-linux-base` | Linux | 116-line `main`, one cube + text |
| `GLFW-windows-base` | Windows | 47-line `main`, empty scene |
| `GLFW-macos-poc` | macOS | 339-line P3 workload |
| `GLFW-linux-poc` | Linux | 333-line copy, 6 lines apart |
| `GLFW-stress` | all desktops | one source with a 3-way `#if` |
| `OpenXR-linux-base` | Linux | 46-line `main` |
| `OpenXR-android-base` | Android | Gradle project |

The cost was not only the six directories for two examples:

- The same `update/render/poll` loop was copied four times.
- The PoC existed twice and had already drifted: `GLFW-macos-poc` enabled
  instancing, `GLFW-linux-poc` never received the call, so the two platforms
  measured different workloads.
- 13 asset files (`shaders/` + `textures/`) were byte-identical in five
  directories and had to be rebuilt and committed five times; `fonts/` existed
  in one directory only.
- Two of the three "base" examples drew nothing, and the Linux cube was
  centred at `(5, 5, 0)` — behind the near plane of a camera at the origin, so
  no base example actually showed content.
- `GLFW-stress` proved that one platform-agnostic source is enough, but it did
  it with an `#if defined(__APPLE__)` chain inside the example.

The goal is one directory per *example scenario*, with the platform difference
expressed exactly once, in a place that is not example code.

## 2. Options

| Option | How it works | Assessment |
| --- | --- | --- |
| **A. Directory per (example, platform)** | the status quo | No shared code, no shared assets, every fix is an N-way edit. Drift is guaranteed (it already happened). Rejected. |
| **B. Directory per example, `#if` in the example source** | select the platform class with a preprocessor chain, as `GLFW-stress` did | Removes the directories, but puts build-matrix knowledge in sample code that is supposed to be the *simplest possible* Evan application. Every example repeats the chain, and each new platform edits every example. Rejected as the default. |
| **C. Directory per example + a shared support target** | one `evan-examples` static library holds the platform bootstrap, the shared loop and the assets; CMake compiles exactly one bootstrap source | Keeps examples free of platform conditionals, centralises the one place that knows the platform matrix, and deduplicates assets. Cost: one indirection between `main.cpp` and the platform class. **Chosen.** |
| **D. Platform factory in the engine** | `evan::createDesktopPlatform(...)` in the library, examples call it | The best long-term ergonomics for application developers, but it is a public API and ABI decision that belongs to the engine, not to the examples. Out of scope here; see §9. |

Option C also answers the "other options" the issue left open:

- C keeps *asset* duplication out of the picture, which neither A nor B does.
- C makes the platform matrix a CMake concern, where the platform is already a
  validated option, instead of a C++ concern.

## 3. Layout

```text
examples/
├── CMakeLists.txt          option, shared asset helper, subdirectory wiring
├── common/                 support target `evan-examples`
│   ├── CMakeLists.txt      picks exactly one platform bootstrap source
│   ├── assets/             shaders/ and textures/ shared by every example
│   ├── headers/evan_examples/Platform.hpp
│   └── sources/
│       ├── MainLoop.cpp
│       ├── Resources.cpp
│       ├── glfw/MacOsPlatform.cpp
│       ├── glfw/LinuxPlatform.cpp
│       ├── glfw/WindowsPlatform.cpp
│       └── openxr/LinuxPlatform.cpp
├── base/                   smallest complete application (one cube)
├── debug/                  optional DebugRenderer walkthrough
├── poc/                    P3 proof-of-concept workload
├── stress/                 stress harness
├── xr-linux/               minimal OpenXR application on a Linux desktop
└── xr-android/             full OpenXR Android application (Gradle)
```

Rules that follow from it:

- An example directory contains only `CMakeLists.txt` and `main.cpp`. It has
  no `#if`, no platform header, no assets.
- The directory name is the target name and the executable name:
  `build/examples/<name>/<name>`. `scripts/run-poc.sh` and
  `scripts/run-stress.sh` rely on that path.
- `common/` is support code, not an example: nothing under `build/examples/`
  is run from it, and it is not installed.

## 4. The support contract

`headers/evan_examples/Platform.hpp` is the only interface an example sees:

| Symbol | Purpose |
| --- | --- |
| `PlatformOptions { title, width, height }` | window requested on desktop; ignored by XR platforms, which own their display |
| `Resources { systemIO, ressourceProvider }` | owns the system IO **and** the provider |
| `createResources(const evan::IPlatform &platform)` | builds both, using the platform cache root as the IO writable root |
| `createPlatform(const PlatformOptions &)` | the platform of the current build |
| `runMainLoop(engine, platform, maxFrames = 0)` | the canonical loop; `maxFrames == 0` runs until the platform closes |

Three details are contractual:

- **`Resources` owns the IO.** `utility::RessourceProvider` keeps a reference to
  the `SystemIO`, so the IO must outlive the provider. Returning both in one
  struct is what makes that impossible to get wrong in an example.
- **The platform is created first.** `createResources` asks the platform for
  its cache root, which becomes the IO writable root the engine persists the
  pipeline cache under, so examples call `createPlatform` before
  `createResources`.
- **`createPlatform` is selected once, in CMake.** `examples/common/CMakeLists.txt`
  adds exactly one of `sources/glfw/*Platform.cpp` or
  `sources/openxr/LinuxPlatform.cpp`, from `BUILD_FOR_GLFW`/`BUILD_FOR_OPENXR`
  and `BUILD_FOR_{MACOS,LINUX,WINDOWS}`. An unsupported combination is a
  configure-time error, not a compile-time surprise.

Because the factory exists in both backends, adding a platform is one file and
one `if` in `common/CMakeLists.txt`; no example changes.

`runMainLoop()` is also where the optional `evan::DebugRenderer` is wired
(`docs/DESIGN_DEBUG_RENDERER.md` §7.2): when the build defines
`EVAN_HAS_DEBUG_RENDERER`, the loop owns one, forwards every polled event to it
and wraps each frame between `beginFrame()` and `endFrame()`. Keeping that
inside `common/` is what lets `base`, `poc` and `xr-linux` keep the cursor ray
without a single `#if` or debug include of their own. `debug` and `stress` do
not use the helper: the walkthrough needs the renderer handle to toggle it at
runtime, and the harness must keep debug draws out of its measurements.

## 5. Assets

`examples/common/assets/` is the single copy of the shaders, their GLSL
sources, the committed SPIR-V and `textures/default_texture.png` (the provider
loads that texture by name). `evan_add_example_assets(target)` copies the tree
next to the executable after each link, because the engine resolves
`shaders/…` and `textures/…` relative to the working directory.

The `fonts/` copy was dropped: no remaining example creates a
`utility::graphic::Text`, and the engine does not load a font on its own.

## 6. Build matrix

| Configure | Targets added under `BUILD_EXAMPLES=ON` |
| --- | --- |
| `BUILD_FOR_GLFW` + `BUILD_FOR_MACOS` | `base`, `poc`, `stress`, `debug`* |
| `BUILD_FOR_GLFW` + `BUILD_FOR_LINUX` | `base`, `poc`, `stress`, `debug`* |
| `BUILD_FOR_GLFW` + `BUILD_FOR_WINDOWS` | `base`, `poc`, `stress`, `debug`* |
| `BUILD_FOR_OPENXR` + `BUILD_FOR_LINUX` | `xr-linux` |
| `BUILD_FOR_OPENXR` + `BUILD_FOR_ANDROID` | `xr-android` (forwards to Gradle) |
| `BUILD_FOR_ANDROID_SURFACE` + `BUILD_FOR_ANDROID` | nothing (the platform has no in-tree example yet) |
| `BUILD_DOCS_ONLY` | nothing (the file returns early) |

`debug` is additionally gated on `BUILD_DEBUG_RENDERER` (default `ON`),
because it includes `DebugRenderer.hpp` without a guard: the header rejects
builds where the module is absent, and the file only makes sense with it.

The desktop scenarios are gated on `BUILD_FOR_GLFW` on purpose: `stress` takes
desktop-only arguments (`--present-mode`, window size) and `poc`/`base` are
desktop scenes. The XR examples are where XR content belongs.

## 7. Migration map

| Before | After |
| --- | --- |
| `GLFW-linux-base/` | `base/` |
| `GLFW-macos-base/`, `GLFW-windows-base/` | removed (they drew nothing; `base` now draws one cube everywhere) |
| `GLFW-macos-poc/`, `GLFW-linux-poc/` | `poc/` |
| `GLFW-stress/` | `stress/` |
| `OpenXR-linux-base/` | `xr-linux/` |
| `OpenXR-android-base/` | `xr-android/` |
| `examples/*/shaders`, `examples/*/textures` | `examples/common/assets/{shaders,textures}` |
| `examples/GLFW-linux-base/fonts` | removed |
| `build/examples/GLFW-stress/GLFW-stress` | `build/examples/stress/stress` |
| `build/examples/GLFW-macos-poc/GLFW-macos-poc` | `build/examples/poc/poc` |

Intended behaviour changes, all documented here so they are not mistaken for
regressions:

- **`base` draws a cube on every desktop.** The old Linux cube sat at
  `(5, 5, 0)` and was outside the frustum; the macOS and Windows bases were
  empty. The new scene is a unit cube in local space placed at `z = -2.5`
  through `Engine::setObjectTransform`, which is also what the PoC exercises.
- **`poc` enables instancing on Linux.** The merged example keeps the macOS
  behaviour (`setInstancingEnabled(true)` with the comment about the shader
  gate); the Linux copy had silently missed it. The PoC measures the merged
  path by design (`docs/DESIGN_P3_OPTIMIZATIONS.md` §4).
- **OpenXR examples are actually added to the build now.** The old
  `if(BUILD_OPENXR)` guard referenced an option that does not exist, so the
  block never ran.
- **`run-poc.sh` and `run-stress.sh` defaults** point at `poc`/`stress`.
- **The release workflow** builds `examples/xr-android`.

Scripts and documents updated with the rename: `scripts/run-poc.sh`,
`scripts/run-stress.sh`, `examples/README.md`, `docs/PROFILING.md`,
`docs/STRESS_TESTING.md`, `docs/POC_RESULTS_P3.md`,
`docs/DESIGN_P3_OPTIMIZATIONS.md`, `docs/DESIGN_MULTIVIEW.md`,
`.agents/skills/stress-test/SKILL.md`, `.github/workflows/release.yml`.

## 8. Adding an example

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
   `examples/CMakeLists.txt` (desktop block or a backend-guarded block).
4. Document it in `examples/README.md`.

No platform header, no `#if`, no asset copy.

## 9. Out of scope and follow-up

- **Engine-level platform factory.** Option D — an `evan::` factory that hides
  the concrete platform classes — is the natural next step, but it changes the
  public API and needs its own design (naming, defaults, XR options, ABI).
  Tracked separately.
- **A single XR example across Linux and Android.** The Android application
  needs `native_app_glue`, an `AssetManager` and a JNI entry point, so it keeps
  its own entry point. Sharing the scene code would need an engine-level
  abstraction that does not exist yet.
- **Shader compilation.** SPIR-V stays committed; `docs/DESIGN_MULTIVIEW.md`
  describes the rebuild contract.

## 10. Verification

- `base`, `poc` and `stress` build from one source each on macOS (checked)
  and are configured identically for Linux and Windows.
- `build/examples/base/base` runs, and the renderer reports
  `meshes: total=30 vis=30 culled=0 skip=0 | draws: calls=30`, i.e. the cube is
  inside the frustum and drawn once per frame.
- `build/examples/stress/stress --meshes 16 --frames 6 --warmup 2` prints its
  `evan stress:` record.
- The unit tests pass (398/398) and the changed sources are
  `clang-format` clean (21.1.8, the CI pin).
- `scripts/run-poc.sh` and `scripts/run-stress.sh` resolve the new default
  paths and complete a short run against `poc` and `stress`.
- `xr-linux` and `xr-android` were not built (no OpenXR runtime or Android NDK
  on the reference machine). `xr-linux` goes through the same shared bootstrap
  the other examples use; `xr-android` keeps its own Gradle project.
