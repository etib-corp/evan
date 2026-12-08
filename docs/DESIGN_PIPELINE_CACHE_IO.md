# Design: route pipeline cache persistence through the utility file system

Status: implemented (#196, #197, #198, #199)
Scope: evan (`PipelineCache`, `DeviceContext`, `Engine`, `IPlatform`, platform
implementations, tests, examples) + `utility` (`SystemIO`, `RessourceProvider`)
Satisfies: issue #141, follow-up of PR #138
Depended on: `utility` gaining file creation (see §5), shipped in the pinned
utility release
Work items: [`docs/issues/`](issues/README.md) — one issue per rollout phase

## 1. Summary

The Vulkan pipeline cache is today persisted with `std::ifstream` /
`std::ofstream` inside `evan::PipelineCache`, while the path it writes to is
computed by `evan::IPlatform` and implemented once per platform. This is the
only I/O path in evan that bypasses the utility file-system abstraction, and it
duplicates platform knowledge (OS cache directory, environment variables, file
name, sub-directory) in an interface that should only describe the platform.

The target is:

- `utility::SystemIO` performs **all** byte I/O for the pipeline cache.
- `utility::RessourceProvider` owns the writable root and resolves the cache
  file path, because it already owns the `SystemIO` instance.
- `PipelineCache` keeps only what is Vulkan-specific: building the device cache
  key, validating a blob, calling `vkCreatePipelineCache` /
  `vkGetPipelineCacheData` / `vkDestroyPipelineCache`, and logging.
- `IPlatform` stops knowing about the pipeline cache entirely; platform code
  only answers "which directory may this application write to?", if it still
  answers anything at all.

The blocker is in `utility`: `SystemIO` can read an existing file (`add`) and
save an already-loaded asset (`save`), but it cannot **create** a file that does
not exist on disk. `save` is also not atomic, while the current evan
implementation writes a temporary file and renames it, a guarantee the
documentation of `PipelineCache` promises. Both must be addressed in `utility`
before the evan side can switch.

## 2. Implementation before this design

| Concern | Where it used to live | Notes |
| --- | --- | --- |
| Blob read | `PipelineCache::readBlob` ([sources/PipelineCache.cpp](../sources/PipelineCache.cpp:62)) | `std::ifstream`, `ate`-sized read |
| Blob write | `PipelineCache::writeBlob` ([sources/PipelineCache.cpp](../sources/PipelineCache.cpp:92)) | temp file + `rename`, creates parent directories |
| Blob validation | `PipelineCache::buildHeader` / `isBlobCompatible` ([sources/PipelineCache.cpp](../sources/PipelineCache.cpp:27)) | correct, Vulkan-specific, stays |
| Cache path policy | `IPlatform::getPipelineCachePath` (removed in #198) | `EVAN_PIPELINE_CACHE_DIR`, `EVAN_PIPELINE_CACHE_DISABLE`, `evan/pipeline.bin`; now `evan::resolvePipelineCachePath` |
| OS cache root | `IPlatform::getDefaultCacheRoot` (removed in #198) | pure virtual, one override per platform; now the non-pure `IPlatform::getCacheRoot` |
| Wiring | `DeviceContext` ctor/dtor ([sources/DeviceContext.cpp](../sources/DeviceContext.cpp:153)) | path passed from platform, `persist()` on destruction |
| Utility read | `SystemIO::add` (utility) | caches the whole file in `_assets` |
| Utility write | `SystemIO::save` (utility) | only saves an asset already present in `_assets`; non-atomic |

Platform roots are currently:

| Platform | Root |
| --- | --- |
| macOS (GLFW) | `$HOME/Library/Caches` |
| Linux (GLFW and OpenXR) | `$XDG_CACHE_HOME`, else `$HOME/.cache` |
| Windows (GLFW) | `%LOCALAPPDATA%` |
| Android (OpenXR) | `getAndroidCacheDirectory(...)` |

`DeviceContext` used to call `platform.getPipelineCachePath()` while
constructing ([sources/DeviceContext.cpp](../sources/DeviceContext.cpp:155)); it
now receives the path resolved by `Engine` through
`evan::resolvePipelineCachePath`. It still calls `_pipelineCache.persist()` in
its destructor
([sources/DeviceContext.cpp](../sources/DeviceContext.cpp:171)). `Engine`
destroys the device context explicitly before the provider is released
([sources/Engine.cpp](../sources/Engine.cpp:171)), which is the lifetime
ordering this design must preserve.

## 3. Problems with the current split

1. **Two file-system implementations.** evan uses `std::fstream` while every
   other asset goes through `utility::SystemIO`. The pipeline cache cannot work
   on a platform whose storage is not a plain OS file (Android APK assets, a
   future sandbox or virtual file system) without platform-specific code.
2. **Platform interface carries policy.** `IPlatform` is about windows,
   surfaces, events and device creation. Cache file naming, environment
   variables and sub-directories are application policy, not platform
   capability. Every new platform must reimplement or override them, and every
   test platform must provide a fake cache root.
3. **The writable root was a protected platform detail.** `getDefaultCacheRoot`
   was protected and only reachable through `getPipelineCachePath`, so the
   application could not reuse it to configure the `SystemIO` it already owns.
4. **The resource provider cannot create files.** `SystemIO::save` writes only
   assets that `add` previously read, and `RessourceProvider` exposes neither
   its `SystemIO` nor a create operation. This is the explicit blocker in the
   issue ("must implement file creation into ressource provider in utility
   first").
5. **Atomicity would silently regress.** `PipelineCache` documents that the
   blob is written atomically. `DefaultSystemIO::save` and
   `AndroidSystemIO::save` open the destination directly, so switching to
   `save` without fixing utility would allow a truncated cache after a crash.
   A cache is only an optimization, but the class contract is documented and
   tested (`WriteBlobKeepsNoTemporaryFileBehind`,
   [tests/sources/test_pipeline_cache.cpp](../tests/sources/test_pipeline_cache.cpp:389)).
6. **Memory retention.** `SystemIO::add` keeps the blob in `_assets` for the
   process lifetime. Pipeline caches are commonly tens of megabytes. The read
   path must either remove the asset after copying it
   (`remove(path, false)`) or use a non-caching read.
7. **String path arithmetic.** `RessourceProvider::resolvePath` concatenates
   `std::string`s. It works for assets but is not `std::filesystem`-aware and
   does not distinguish asset paths from writable paths.

## 4. Affected modules (and modules that are *not* affected)

The issue lists many modules; the actual blast radius is smaller.

| Module | Impact |
| --- | --- |
| `evan::PipelineCache` | **Changed**: remove `std::fstream`, take an IO abstraction |
| `evan::DeviceContext` | **Changed**: receive the provider/`SystemIO` and the resolved path |
| `evan::Engine` | **Changed**: forward the provider to the device context |
| `evan::IPlatform` + 5 platform classes | **Changed**: cache path API removed; optional root-only API |
| `utility::SystemIO` / `DefaultSystemIO` / `AndroidSystemIO` | **Changed** (external repo): `create`, atomic write, writable root |
| `utility::RessourceProvider` | **Changed** (external repo): expose IO and resolve/cache path |
| Tests `test_pipeline_cache.cpp`, fake platforms | **Changed**: new IO injection and path tests |
| Examples (GLFW/OpenXR) | **Changed**: construct `SystemIO` with a writable root if the API requires it |
| `Renderer` | **Unchanged**: only consumes `getPipelineCache().getHandle()` |
| `Swapchain`, `SwapchainContext`, `Event`, ECS, systems, components | **Unchanged** |
| `utility` math, logger | **Unchanged** |
| guillaume / xider | **Unchanged** (they call `evan::Engine`, whose public constructor stays the same) |

## 5. Prerequisite: `utility` changes (separate repository)

These changes must land and be released before evan can depend on them.

### 5.1 `SystemIO`: create a file and write it atomically

```cpp
class SystemIO
{
public:
    // Existing: loadDirectory, add, remove, save, exists, open ...

    /// Creates or replaces a managed file from raw bytes.
    /// Creates missing parent directories.
    /// The write is atomic: a temporary file next to @p path is renamed over
    /// it, so a concurrent reader never observes a partial file.
    virtual std::shared_ptr<utility::File> create(
        const std::string &path,
        const std::vector<std::byte> &content) = 0;

    std::shared_ptr<utility::File> create(
        const std::filesystem::path &path,
        const std::vector<std::byte> &content);

    /// Root directory the implementation may write to, empty when none.
    virtual const std::filesystem::path &getWritableRoot() const = 0;
};
```

Contract details:

- `create` returns `nullptr` on any failure and logs.
- `create` updates `_assets` so a following `open` returns the new content.
- `create` rejects empty content (the pipeline cache never persists an empty
  blob).
- `save` must be made atomic as well, or `create` must be the only write path
  used by evan and `save`'s behavior must be documented as non-atomic.
- `NormalizePath` must stay consistent between `create`, `add`, `save` and
  `remove`; prefer one helper and `std::filesystem::path`.
- `remove(path, /*save=*/false)` must continue to drop an asset from memory
  without touching disk; evan will use it after reading the blob.

### 5.2 Implementations

- `DefaultSystemIO(const std::filesystem::path &writableRoot = {})`: stores
  the root; `create`/`save` resolve relative paths against it (or the current
  working directory when empty, preserving today's behavior). Default
  constructor remains source compatible.
- `AndroidSystemIO(AAssetManager *assets,
  const std::filesystem::path &writableRoot)`: `add` keeps reading from the
  APK; `create`/`save` may only write under `writableRoot` (the app's
  `filesDir` or `cacheDir`). Writes to an APK path return `nullptr`.
- Both implementations must keep `getWritableRoot()` cheap and non-throwing.

### 5.3 `RessourceProvider`: expose the IO and resolve the cache path

```cpp
class RessourceProvider
{
public:
    // Existing constructor: RessourceProvider(SystemIO &systemInterface,
    //                                        const std::string &basePath = "");

    /// The IO instance this provider loads assets through.
    SystemIO &getSystemInterface() const noexcept;

    /// Asset base path, empty when not configured.
    const std::string &getBasePath() const noexcept;

    /// Resolve an asset path through the base path (currently private
    /// resolvePath; may stay private if createFile/openFile below are added).
    std::string resolvePath(const std::string &path) const;

    /// Resolve a machine-owned file below `<writableRoot>/evan/`.
    /// @return Empty when the SystemIO has no writable root.
    std::string resolveCachePath(const std::string &name) const;

    /// Create a cache file; empty path or empty bytes return nullptr.
    std::shared_ptr<File> createCacheFile(const std::string &name,
                                          const std::vector<std::byte> &bytes);

    /// Open a cache file and drop it from the in-memory asset map afterwards.
    bool readCacheFile(const std::string &name, std::vector<std::byte> &out);
};
```

Only the pieces evan actually needs should be added; `resolveCachePath` may be
enough if evan keeps `SystemIO` calls in `PipelineCache`. The important points
are: (a) the provider exposes its IO (or cache helpers), and (b) the writable
root lives in the file-system layer, not in `IPlatform`.

### 5.4 Dependency pinning

`CMakeLists.txt` currently fetches `utility` at `GIT_TAG main`
([CMakeLists.txt](../CMakeLists.txt:116)). Once the utility release exists, pin
it to that release tag. This is required by the repository rules (dependency
version changes need human approval) and prevents evan from breaking when
`utility/main` moves.

## 6. Evan changes

### 6.1 `PipelineCache`: keep Vulkan, drop the file system

```cpp
class PipelineCache
{
public:
    // Unchanged: buildHeader, isBlobCompatible, getHandle

    /// @param io   File system used to load/persist the blob. Must outlive the
    ///             cache.
    /// @param path Cache file path, empty to keep the cache in memory only.
    void init(VkDevice device,
              VkPhysicalDevice physicalDevice,
              utility::SystemIO &io,
              const std::filesystem::path &path);

    /// Unchanged signature; uses the IO and path captured by init().
    void persist();

private:
    utility::SystemIO *_io = nullptr;

    // Existing: _device, _handle, _path, _expectedHeader
};
```

- Delete `readBlob` / `writeBlob` implementations and their `<fstream>` /
  `<system_error>` includes.
- `init`:
  1. `_io = &io`, `_path = path`.
  2. If the path is empty or IO is unavailable, create an empty cache.
  3. Otherwise read through the IO, validate with `isBlobCompatible`, pass the
     blob to `vkCreatePipelineCache`.
  4. Keep the existing fallback when the driver rejects a validated blob.
- `persist`: `vkGetPipelineCacheData`, then write through the IO. The IO owns
  directory creation and atomic replacement.
- `isPersistent()` returns `_io != nullptr && !_path.empty()`.
- Optional compatibility shim: keep
  `static bool readBlob(SystemIO &, path, out)` /
  `writeBlob(SystemIO &, path, blob)` as thin wrappers so the existing tests
  change minimally. Do **not** keep the `std::fstream` versions.

README-style contract to preserve in the header:

- Every failure stays non-fatal and leaves the renderer compiling uncached.
- The IO must outlive the cache; `DeviceContext` guarantees this because
  `Engine::~Engine` resets the device context before the provider and the
  `SystemIO` are released.
- The cache is written atomically by `SystemIO::create`.

### 6.2 `DeviceContext`: inject the IO

```cpp
DeviceContext(const IPlatform &platform,
              utility::SystemIO &systemIO,
              std::filesystem::path pipelineCachePath);

~DeviceContext(); // persists through the stored IO
```

- `PipelineCache` stores the IO pointer; `DeviceContext` does not need a new
  member beyond what `PipelineCache` already keeps.
- Constructor: takes the injected path instead of asking the platform.
- Destructor: unchanged `_pipelineCache.persist()` before `destroy()`.

Why not pass `RessourceProvider &`? `DeviceContext.hpp` is a public header; a
forward declaration of `utility::SystemIO` avoids pulling the full provider
(and `stb`) into every translation unit that includes `DeviceContext.hpp`.
`Engine` is the right place to translate provider + platform into a path.

### 6.3 `Engine`: resolve the path once

```cpp
_deviceContext = std::make_shared<DeviceContext>(
    *platform,
    _ressourceProvider->getSystemInterface(),
    evan::resolvePipelineCachePath(*_ressourceProvider, *platform));
```

Add a small free function (`headers/evan/PipelineCachePath.hpp` and
`sources/PipelineCachePath.cpp`):

```cpp
namespace evan
{
    /// Applies EVAN_PIPELINE_CACHE_DIR / EVAN_PIPELINE_CACHE_DISABLE, then
    /// resolves <root>/evan/pipeline.bin. Returns {} to disable persistence.
    std::filesystem::path
        resolvePipelineCachePath(const utility::RessourceProvider &provider,
                                 const IPlatform &platform);

    /// Same policy applied to one explicit root, without a provider.
    std::filesystem::path
        resolvePipelineCachePath(const std::filesystem::path &cacheRoot);
}
```

Moving the env-var/file-name policy out of `IPlatform` into one function keeps
the policy testable without a fake platform, and lets the provider/root win
when it has one. The environment variables are decoded once, in an
anonymous-namespace helper shared by both overloads.

The root overload keeps the policy testable, and usable by callers that already
hold a writable root, without a provider or a platform. It also backed the
`IPlatform::getPipelineCachePath()` compatibility shim, which #198 removed.

Now that #196 has landed, the resolver result is handed to `DeviceContext`
through the constructor of §6.2, which takes the `utility::SystemIO &` in
front of the path. The intermediate path-only and platform-only constructors
are dropped: the only way to build a device context is the one `Engine` uses,
so no caller can forget the IO the cache needs to persist.

### 6.4 `IPlatform`: cache policy gone

#197 added the public root accessor and kept `getPipelineCachePath()` as a
compatibility shim. #198 finished the cleanup, so the interface no longer knows
about the pipeline cache at all. What it exposes today:

```cpp
/// Directory the platform allows the application to write user data to.
/// Empty when the platform has none.
[[nodiscard]] virtual std::filesystem::path getCacheRoot() const
{
    return {};
}
```

- This is the only OS-level question left. It is not pure virtual, so a
  platform without a writable location inherits the empty default instead of
  implementing a stub.
- Each platform overrides `getCacheRoot()` from its public section; the per-OS
  bodies moved there from the former protected `getDefaultCacheRoot()`.
- `getPipelineCachePath()` and `getDefaultCacheRoot()` are deleted, along with
  `sources/IPlatform.cpp`, which only forwarded to the resolver.
- The environment-variable and file-name policy lives only in
  `evan::resolvePipelineCachePath`, so `IPlatform` keeps no cache-specific
  method or comment.
- `resolvePipelineCachePath(provider, platform)` keeps its platform fallback:
  the accessor stays useful for both the examples that build their `SystemIO`
  from it and providers that have no writable root.

Deleting virtual methods changes the vtable and is a public API/ABI break; it
was approved per `AGENTS.md` before #198.

### 6.5 Examples

Desktop examples used to build the IO without a root:

```cpp
auto systemIO = std::make_shared<utility::DefaultSystemIO>();
auto ressourceProvider = std::make_shared<utility::RessourceProvider>(*systemIO);
```

They now pass the platform cache root, so the provider resolves the pipeline
cache under it:

```cpp
auto platform  = evan::examples::createPlatform(options);
auto resources = evan::examples::createResources(*platform);

// examples/common/sources/Resources.cpp
auto systemIO =
    std::make_shared<utility::DefaultSystemIO>(platform.getCacheRoot());
auto ressourceProvider =
    std::make_shared<utility::RessourceProvider>(*systemIO);
```

The platform is therefore created before the resources in every example.
Android already has an application-specific cache directory; the example
creates `AndroidXrPlatform` first and passes its `getCacheRoot()` to
`AndroidSystemIO` next to the asset manager. An empty root there only disables
persistence, with an info log.

The `evan::Engine` constructor signature does not change, so guillaume and
xider are unaffected.

## 7. Phased rollout

The cross-repository dependency makes a single big-bang change risky. Land it
in four reviewable steps.

1. **Utility release (external).**
   Add `SystemIO::create`, the writable root and atomic `save`; expose the IO
   and cache helpers from `RessourceProvider`; add utility tests (create,
   replace, atomic temporary cleanup, Android writable-root refusal).
   Pin the released tag in evan's `CMakeLists.txt`.
   *Gate:* utility CI green; evan still builds and its current pipeline cache
   tests pass without code changes.

2. **Evan, IO injection (internal).**
   Refactor `PipelineCache` to use `utility::SystemIO`; add the overloads and
   keep behavior identical. Add a `FakeSystemIO` / temp-directory test.
   `DeviceContext` takes the IO and path. `Engine` still computes the path
   through a temporary call to `platform.getPipelineCachePath()`.
   *Gate:* `ctest` green, including round-trip, replace, missing-file,
   corrupt-blob, and no-temporary-file tests; manual run shows the cache is
   reused across two launches.

3. **Evan, path ownership (internal).** *Landed in #197.*
   Move environment-variable/file-name policy into
   `resolvePipelineCachePath`. Use the provider's writable root when present,
   fall back to the platform root. Update examples.
   *Gate:* tests for override, disable, no-root and provider-root precedence;
   GLFW macOS/Linux/Windows and OpenXR Linux still persist across runs.

4. **Evan, platform cleanup (internal, API change).** *Landed in #198.*
   Removed `getPipelineCachePath` / `getDefaultCacheRoot`; `getCacheRoot` is the
   only OS-level question left. Updated all platform classes, the
   `TestablePlatform` fixture, `test_desktop_backend.cpp`,
   `test_backend_abstraction.cpp` and `test_platform_ar.cpp`.
   *Gate:* full matrix build (GLFW/OpenXR, macOS/Linux/Windows/Android where
   available), `ctest`, `./scripts/run-clang-format.sh`.

## 8. Test plan

Unit tests (`tests/sources/test_pipeline_cache.cpp`, plus a fake IO):

| Test | Expectation |
| --- | --- |
| `ReadMissingCacheFile` | returns false, output empty, no exception |
| `CreateThenReadRoundTrip` | exact bytes survive |
| `CreateReplacesExistingFile` | second blob wins |
| `CreateRejectsEmptyBlob` | returns nullptr/false, no file |
| `CreateCreatesParentDirectories` | nested path works |
| `CreateLeavesNoTemporaryFile` | directory contains only the cache file |
| `ReadDropsBlobFromAssetCache` | provider/IO memory does not retain the blob |
| `RejectsBlobFromAnotherDevice` | existing validation tests keep passing |
| `ProviderRootWins` | path is `<root>/evan/pipeline.bin` |
| `OverrideWins` | `EVAN_PIPELINE_CACHE_DIR` wins |
| `DisableSwitch` / `DisableSwitchZero` | `EVAN_PIPELINE_CACHE_DISABLE` disables unless `0` |
| `NoWritableLocation` / `PlatformRootFallback` | empty path or platform root, never a failure |
| `EmptyOverrideFallsThrough` | an empty override keeps the provider/platform root |
| `AndroidWritableRootRequired` (Android-only) | APK path refused, app cache path accepted |

Integration check (manual, not CI): run a GLFW example twice, confirm the
second launch logs `Reusing persisted pipeline cache`, then delete the file
and confirm a fresh cache is created.

No test should depend on a real GPU or a real user cache directory; use a
temporary directory or the fake IO.

## 9. Risks and mitigations

| Risk | Mitigation |
| --- | --- |
| Cross-repo merge order | Utility first, pinned tag; phases 2–4 cannot start until phase 1 is released |
| Atomicity regression | Make `SystemIO::create` atomic and test "no temporary file"; keep the documented contract |
| Lifetime: `PipelineCache` uses an IO that died first | IO must outlive the cache; `Engine::~Engine` already resets `_deviceContext` before provider teardown — document and keep this ordering |
| Memory retention of the blob | Drop the asset after reading (`remove(path, false)`) or use a non-caching read |
| Android writable root missing | `getWritableRoot()` empty ⇒ persistence disabled with an info log, never a hard failure |
| Windows/macOS path separators | Resolve with `std::filesystem::path`, not string concatenation; keep one normalization helper |
| Public API/ABI break removing `IPlatform` methods | Explicit approval; update every platform, fake platform and test in the same PR |
| `utility` `save` semantics differ from `create` | Document which one evan uses; prefer `create` for machine-owned files |

## 10. Alternatives considered

1. **Keep `std::fstream` and only move the path.** Solves the platform-policy
   problem but leaves evan with a second file-system implementation and does
   not help Android/sandboxed storage. Rejected.
2. **Give `PipelineCache` a `RessourceProvider &` directly.** Simpler wiring
   but pulls a heavy public header into `DeviceContext.hpp` and couples the
   Vulkan cache to asset loading. Rejected in favor of `SystemIO &` plus a
   resolver.
3. **Add a new `evan::FileSystem` interface instead of extending
   `SystemIO`.** Keeps evan independent of utility changes, but duplicates the
   abstraction the issue explicitly wants to reuse. Rejected.
4. **Write through `SystemIO::save` and register a synthetic asset.** Requires
   access to the protected `_assets` map or a derived class; relies on an
   implementation detail. Rejected.

## 11. Open questions

1. Should the writable root live on `SystemIO`, on `RessourceProvider`, or be
   passed to `RessourceProvider` as a second constructor argument? The
   recommendation is `SystemIO`, with the provider resolving
   `<root>/evan/pipeline.bin`.
2. Are `EVAN_PIPELINE_CACHE_DIR` and `EVAN_PIPELINE_CACHE_DISABLE` considered
   evan policy (stay in evan) or generic utility policy (move to utility)? The
   recommendation is to keep them in evan, because they are engine-specific.
3. Do we keep the path-based `PipelineCache::readBlob` / `writeBlob` as
   deprecated shims for downstream users, or remove them in the same release?
   The recommendation is IO-overload shims only; the fstream versions are
   internal implementation details and can go.
4. Can `utility` guarantee atomic `create` on Android's writable root? If not,
   the contract must explicitly weaken persistence (still non-fatal) or evan
   must keep its own temporary-file fallback.

## 12. Definition of done

- [ ] `utility` release with `SystemIO::create`, writable root and atomic write
      is tagged and pinned in `CMakeLists.txt`.
- [ ] `PipelineCache` contains no `<fstream>` / `std::filesystem` file I/O.
- [ ] `DeviceContext` receives its IO and cache path; `Engine` resolves them
      through the provider.
- [x] `IPlatform` no longer computes a pipeline cache path or file name.
- [ ] Every platform and fake platform compiles on the full build matrix.
- [ ] `ctest --output-on-failure` passes, including the new IO tests.
- [ ] `./scripts/run-clang-format.sh` is clean.
- [ ] A two-launch manual run shows the cached pipelines are reused.
