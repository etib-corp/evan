# Evan

Evan is the rendering and runtime layer used by XIDER. It provides the Vulkan
graphics pipeline, platform backends for OpenXR, GLFW and Android native
windows, and the frame/update loop that drives the application.

## What It Provides

- Vulkan-based rendering and swapchain management.
- Desktop, XR and Android window platform abstractions.
- Mesh, shader, and material helpers.
- Optional backend integration for OpenXR, GLFW or Android native windows.

## Key Concepts

- **Engine** — owns the frame loop and coordinates update, draw, and present.
- **Platform** — abstracts the target backend (OpenXR, GLFW or Android surface)
  and platform (Android, Linux, Windows, macOS).
- **Device & swapchain** — manage Vulkan resources and frame ownership.
- **Render objects** — GPU meshes registered through the engine and drawn each
  frame.
- **Mesh / shader / material** — describe renderable content.

## Quickstart

Evan is a library; it is consumed by an application (such as XIDER) that
provides a platform implementation. A minimal setup selects one backend and one
platform:

```sh
cmake -S . -B build \
  -DBUILD_FOR_GLFW=ON \
  -DBUILD_FOR_LINUX=ON
cmake --build build
```

## Building

### Dependencies

- CMake 3.10+
- A C++20 compiler
- The Android NDK, configured through its CMake toolchain file (only for
  `BUILD_FOR_ANDROID`)
- The Vulkan SDK (download from [LunarG](https://vulkan.lunarg.com/sdk/home)),
  or the Homebrew Vulkan loader and MoltenVK on macOS (see
  [macOS (Homebrew)](#macos-homebrew))
- Doxygen + Graphviz (only for `-DBUILD_DOCS=ON`)

Evan fetches its dependencies (Utility, GLM, STB) via CMake `FetchContent`.

### Configure and build

Select exactly one backend and one platform. Unsupported pairs are rejected
at configure time:

| Platform | Backends | Presentation |
| --- | --- | --- |
| Linux | `BUILD_FOR_GLFW`, `BUILD_FOR_OPENXR` | GLFW window, XR session |
| macOS | `BUILD_FOR_GLFW` | GLFW window (MoltenVK) |
| Windows | `BUILD_FOR_GLFW` | GLFW window |
| Android | `BUILD_FOR_OPENXR`, `BUILD_FOR_ANDROID_SURFACE` | XR session, `ANativeWindow` surface |

```sh
cmake -S . -B build \
  -DBUILD_FOR_GLFW=ON \
  -DBUILD_FOR_LINUX=ON \
  -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

For an Android native window build, pass the NDK toolchain:

```sh
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 \
  -DBUILD_FOR_ANDROID=ON \
  -DBUILD_FOR_ANDROID_SURFACE=ON
cmake --build build
```

The application still provides `android_main()` and links
`android_native_app_glue`; Evan only includes the glue headers of the NDK.

Optional options:

- `-DBUILD_TESTING=ON` — build and run the test suite. See
  [Testing & Coverage](docs/TESTING.md) for coverage reports.
- `-DBUILD_DOCS=ON` — build Doxygen documentation.
- `-DBUILD_BENCHMARKS=ON` — build the benchmark harness.

### macOS (Homebrew)

The Vulkan SDK is optional on macOS: the Homebrew Vulkan loader and MoltenVK
provide the headers, loader, and ICD. GLFW is fetched by CMake, so it does not
need to be installed separately.

```sh
brew install cmake vulkan-headers vulkan-loader molten-vk
```

Select the macOS platform and, if CMake was not installed by Homebrew, point
it at the Homebrew prefix so `find_package(Vulkan)` can locate the headers and
loader:

```sh
cmake -S . -B build \
  -DBUILD_FOR_GLFW=ON \
  -DBUILD_FOR_MACOS=ON \
  -DBUILD_TESTING=ON \
  -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build build
ctest --test-dir build --output-on-failure
```

The Homebrew loader searches `$(brew --prefix)/etc/vulkan/icd.d`, where the
`molten-vk` formula installs its driver manifest, so no extra configuration is
normally needed. If another loader or ICD takes precedence, select the
Homebrew driver explicitly:

```sh
export VK_DRIVER_FILES="$(brew --prefix molten-vk)/etc/vulkan/icd.d/MoltenVK_icd.json"
```

Evan passes the linked `vkGetInstanceProcAddr` to GLFW before `glfwInit()`, so
the examples run without pointing `DYLD_LIBRARY_PATH` at the Homebrew loader
directory.

## Consuming as a dependency

Once installed, downstream projects can use `find_package(evan)`:

```sh
cmake --install build --prefix /path/to/prefix
```

```cmake
find_package(evan REQUIRED)
target_link_libraries(my_app PRIVATE evan::evan)
```

## Documentation

- [How Evan Works](docs/HOW_EVAN_WORKS.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Getting Started](docs/GETTING_STARTED.md)
- [Versioning & Support](docs/VERSIONING.md)
- [Technical Choices](docs/TECHNICAL_CHOICES.md)
- [Code Conventions](docs/CODE_CONVENTIONS.md)
- [Commit Conventions](docs/COMMIT_CONVENTIONS.md)
- [Testing & Coverage](docs/TESTING.md)

## Contributing

We welcome contributions from the community! If you're interested in
contributing to Evan, please check out our
[Contributing Guidelines](CONTRIBUTING.md) for more information on how to get
involved.

## License

Evan is released under the [MIT License](LICENSE). See
[CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) for our community standards and
[SECURITY.md](SECURITY.md) for reporting vulnerabilities.
