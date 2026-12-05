# Design: optional `DebugRenderer` for debug visualisation

Status: implemented (phase 1; phases 2–3 remain future work)
Scope: evan (`Engine`, `Renderer` interface only, a new optional `DebugRenderer`
module), build files, tests and the sample programs
Satisfies: audit finding **A-015** (debug ray creates/destroys GPU buffers in
the input path)
Depends on: per-view instance transforms (`RenderObject::setTransform`,
`Renderer::drawFrame` instance upload) and `GPUShader::declaresInstanceInputs`,
both already landed
Tracking: follow-up to the short-term `GPUMesh::updateVertices()` fix
Priority: medium (deferrable for beta; required to keep the input/render path
clean)

---

## 1. Origin and summary

Finding A-015 reported that `Engine::handleMouseMotionEvent()` and
`Engine::handleHandMotionEvent()` called `addMesh()` / `removeObject()` on
every cursor or hand motion event just to draw a debug ray. The short-term fix
made the ray a single persistent mesh whose vertices are rewritten in place.

That removed the buffer churn, but the debug visualisation is still:

- **baked into `Engine`'s input path** (`sources/Engine.cpp`),
- **regenerated in world space on every event** because the ray mesh is built
  from `RayF::convertToMesh()`, and
- **unconditionally active**, with no build-time or runtime switch.

This document proposes moving it into an optional `DebugRenderer` and
documents every file, behaviour and build-matrix consequence of doing so.

### 1.1 Decision summary

| # | Question | Decision |
| - | -------- | -------- |
| D1 | How do we get per-object transforms? | **Reuse what exists.** The renderer already uploads one model matrix per object through the per-view instance buffer. No push constants, no per-object UBO, no shader change. |
| D2 | Where does debug drawing live? | A new standalone `evan::DebugRenderer` (`headers/evan/DebugRenderer.hpp`, `sources/DebugRenderer.cpp`) built only on `Engine`'s public API. |
| D3 | How is it switched on/off? | Build-time `BUILD_DEBUG_RENDERER` (default `ON`) exporting the public define `EVAN_HAS_DEBUG_RENDERER`, plus runtime `setEnabled(bool)`. |
| D4 | What happens to `Engine`? | `updateDebugRay()`, `_debugRayObjectID` and `handleHandMotionEvent()` are deleted; `handleMouseMotionEvent()` keeps only camera rotation. The engine retains no debug logic and no debug state — only the `friend class DebugRenderer;` declaration (D9). |
| D5 | How does the ray reach `DebugRenderer`? | The application forwards input events through the existing `utility::Engine::setEventCallback()`; `DebugRenderer` turns cursor position / hand aim into transforms. No hooks, no observers, no callbacks inside `Engine`. |
| D6 | What geometry does `DebugRenderer` keep? | One unit primitive per (shape, colour), stored in local space and placed with a model matrix. Vertex data is written once at creation. |
| D7 | How are primitives hidden? | Removal at `endFrame()` / `setEnabled(false)` in phases 1–2. A per-object `visible` flag is a phase-3 optimisation only if transient primitives are actually added. |
| D8 | How are debug colours stored? | **Baked into the mesh vertices.** Arbitrary colours are allowed; one cached mesh per `(shape, colour)` pair, no palette restriction. |
| D9 | How is the instance-input shader capability checked? | A `friend class DebugRenderer;` declaration inside `Engine`. `DebugRenderer` reads `RessourceManager`/`GPUShader` internals directly, so no public API is added. |

---

## 2. What is actually in the tree today

This section records the code facts the plan is built on. Two of them differ
from the A-015 description, and getting them wrong would lead to a much larger
and riskier refactor.

### 2.1 The input path

`sources/Engine.cpp`:

- `handleMouseMotionEvent()` computes a ray with
  `getView().viewPointToRay(currentPosition)` **only** to call
  `updateDebugRay(ray)`. The ray is not used for anything else; the camera
  rotation below uses the mouse delta, not the ray.
- `handleHandMotionEvent()` builds a ray from the hand aim and calls
  `updateDebugRay(ray)`. Every other parameter (`position`, `orientation`,
  `movementSpeed`, `rotationSpeed`, `deltaTime`) is unused. **The handler
  exists solely for the debug ray.**
- `updateDebugRay()` builds a fresh `utility::graphic::Mesh` with
  `RayF::convertToMesh(10.0f, 0.01f, 16, { 0, 255, 0, 255 })` and either adds
  the object (first call) or rewrites its vertices through
  `RenderObject::updateMeshes()`.

So the short-term fix is alive at the bottom of the stack
(`GPUMesh::updateVertices()` / `RenderObject::updateMeshes()` reuse the
buffers), but `Engine` still regenerates the world-space ray mesh on every
event.

### 2.2 Per-object transforms already exist

A-015 item 1 asks for "per-object model-matrix support (push constants or a
per-object uniform)". This part has landed already:

- `RenderObject` owns a `glm::mat4 _transform` with
  `setTransform()` / `getTransform()` (`headers/evan/RenderObject.hpp`).
- `Engine::setObjectTransform(size_t, const glm::mat4 &)` exposes it
  (`headers/evan/Engine.hpp`, `sources/Engine.cpp`).
- `Renderer::drawFrame()` reads `object->getTransform()` once per object,
  uploads it into the per-view instance buffer and binds that buffer as vertex
  input locations 3–6 (`sources/Renderer.cpp`).
- `Frame::UniformBufferObject::model` stays `glm::mat4(1.0f)` on purpose:
  the object pose travels through the instance matrix, not through the UBO
  (`sources/Renderer.cpp` `updateUniformBuffer()` and
  `updateMultiviewUniformBuffer()`).

**Consequence:** no push constants, no dynamic uniform buffer and no shader
edits are needed for this refactor. The existing instance path is the
per-object transform mechanism.

### 2.3 The current ray is drawn with a shader that ignores the transform

This is the most important detail for the implementation.

`Engine::updateDebugRay()` calls:

```cpp
this->addMesh(rayMesh, "mesh_material");
```

`addMesh()`'s third parameter (`shader`) defaults to `"default"`. Because the
`mesh_material` material is bound to the `mesh` shader, the engine interprets
`"default"` as a request for a material variant and draws the ray through the
`default` pipeline.

- `examples/*/shaders/src/mesh.vert` declares `inModel0..3` and applies the
  instance matrix.
- `examples/*/shaders/src/default.vert` does **not** declare the instance
  inputs; it only applies `ubo.model` (identity).

The renderer binds the instance buffer regardless, but a shader that ignores
it draws at the identity transform (`Renderer` only gates *run merging* on
`GPUShader::declaresInstanceInputs()`, not the per-draw transform upload).

**Consequence:** a `DebugRenderer` that stores a unit ray and sets a transform
must draw through a pipeline whose vertex shader declares the instance matrix.
In practice that means passing the material's own shader explicitly:

```cpp
engine.addMesh(unitRayMesh, "mesh_material", "mesh");
```

With `"mesh"` the bound shader equals the requested shader, so
`Engine::addMesh()` creates no material variant and the ray uses
`mesh.vert` / `mesh.frag` (vertex colour, no texture lookup). This also keeps
the ray inside the normal opaque pipeline: same depth test, same culling, same
batching.

If an application ships a `mesh` shader that does not declare instance inputs,
the transform will be silently ignored. The design therefore validates this
once (see §5.7) instead of relying on documentation alone.

### 2.4 Other relevant facts

- `RenderObject` construction pulls each mesh from `DeviceContext`'s
  `GeometryCache`, so identical unit primitives share vertex/index buffers.
  Two rays with the same shape and colour cost one GPU buffer set.
- `Engine::addMesh()` calls `RessourceManager::sync()`. That call is
  version-cached and returns immediately when nothing changed, so creating a
  primitive is cheap — but it still allocates a `GPUMesh` entry and a registry
  slot, which is why creation must not happen per event.
- `Engine::removeObject()` ignores its `Renderable` argument and only uses the
  object id, so `DebugRenderer` can pass `nullptr`.
- `Engine::getView()` is public and `ViewF::viewPointToRay()` throws
  `std::out_of_range` outside the viewport; the current code already catches
  it.
- `Engine::pollEvents()` applies the XR view offset to hand aims before
  dispatching events, so a `DebugRenderer` fed from the application callback
  receives the same world-space aim the input path sees today.

---

## 3. Goals and non-goals

**Goals**

1. No debug drawing code, ray math, or debug object id inside `Engine`'s input
   path.
2. Debug primitives are created once, stored in local space, and placed by a
   per-object transform; no vertex writes and no buffer churn per event.
3. Debug visualisation can be compiled out (`BUILD_DEBUG_RENDERER=OFF`) and
   switched off at runtime.
4. No regression of the existing green mouse/hand ray when the debug renderer
   is enabled, on both the GLFW and OpenXR backends.
5. Keep the `Renderer`/`Frame`/shader contract unchanged.

**Non-goals (for this change)**

- Immediate-mode debug drawing with arbitrary per-frame geometry counts. The
  pool in §5.6 covers it later; phase 1 only needs a handful of persistent
  primitives.
- Depth-test-free overlays (always-on-top gizmos), text labels, or gizmo
  interaction. Those need a new pipeline variant (depth test off) and are a
  separate design.
- Changing the material/push-constant/descriptor model. The white fragment
  push constant stays as it is.
- Making `guillaume`/`xider` aware of `DebugRenderer`.

---

## 4. Target architecture

### 4.1 Component diagram

```mermaid
graph TD
    App[Application / sample] -->|owns| Engine[Engine]
    App -->|owns| DebugRenderer[DebugRenderer]
    App -->|setEventCallback| Engine

    DebugRenderer -->|addMesh / setObjectTransform / removeObject| Engine
    DebugRenderer -->|reads| View[ViewF from Engine::getView]

    Engine --> Renderer[Renderer]
    Renderer --> RenderObject[RenderObject + transform]
    RenderObject --> GPUMesh[GPUMesh]

    subgraph Optional["BUILD_DEBUG_RENDERER"]
        DebugRenderer
        DebugGeometry[DebugGeometry helpers]
    end

    DebugRenderer -.-> DebugGeometry
```

Dependency direction stays one-way: `DebugRenderer` depends on `Engine`'s
public API, never the reverse. `Engine` and `Renderer` do not include the
debug header, so disabling the feature removes it from the dependency graph
entirely.

### 4.2 Layer rules

| Layer | May know about debug drawing? | Why |
| ----- | ----------------------------- | --- |
| Application / sample | yes | decides whether to construct `DebugRenderer` and forward events |
| `DebugRenderer` | yes | owns the feature |
| `Engine` | **no** | must stay free of debug-only state and allocations. Its only trace of the feature is `friend class DebugRenderer;`, which adds no member, no include and no runtime cost. |
| `Renderer` | **no** (only generic `RenderObject` transforms/visibility) | debug content is ordinary scene content to it |
| `Frame` / shaders | **no** | the instance-matrix contract is unchanged |

---

## 5. `DebugRenderer` design

### 5.1 Public header sketch

```cpp
// headers/evan/DebugRenderer.hpp
#pragma once

#ifndef EVAN_HAS_DEBUG_RENDERER
#error "evan was built without BUILD_DEBUG_RENDERER"
#endif

#include <evan/Engine.hpp>

#include <cstdint>
#include <optional>

namespace evan
{
    class DebugRenderer
    {
        public:
        using PrimitiveId = std::uint32_t;
        static constexpr PrimitiveId kInvalidPrimitive = 0;

        enum class RayChannel: std::uint8_t {
            Cursor,      ///< Desktop cursor ray, recomputed from the view.
            LeftHand,    ///< XR left-hand aim ray.
            RightHand    ///< XR right-hand aim ray.
        };

        struct Style {
            utility::graphic::Color32Bit color { 0, 255, 0, 255 };
            float radius = 0.01f;
            float length = 10.0f;
        };

        explicit DebugRenderer(Engine &engine);
        ~DebugRenderer();

        DebugRenderer(const DebugRenderer &) = delete;
        DebugRenderer &operator=(const DebugRenderer &) = delete;

        void setEnabled(bool enabled);
        [[nodiscard]] bool isEnabled() const noexcept;

        /// Feeds every event the application receives; ignores unrelated ones.
        void onEvent(const std::shared_ptr<utility::event::Event> &event);

        /// Direct feeds for applications that already decode their events.
        void setCursorPosition(const utility::math::Vector2F &position);
        void setHandRay(RayChannel channel,
                        const utility::graphic::RayF &ray);

        [[nodiscard]] std::size_t primitiveCount() const noexcept;

        /// Frame hooks: call beginFrame() after Engine::update() and before
        /// Engine::render(), then endFrame() after Engine::pollEvents().
        void beginFrame(const utility::graphic::ViewF &view);
        void endFrame();

        // A default argument cannot name a nested type with a default member
        // initializer inside the enclosing class definition, so the default
        // style is a separate overload.
        PrimitiveId drawRay(const utility::graphic::RayF &ray);
        PrimitiveId drawRay(const utility::graphic::RayF &ray,
                            const Style &style);
        PrimitiveId drawLine(const utility::math::Vector3F &from,
                             const utility::math::Vector3F &to);
        PrimitiveId drawLine(const utility::math::Vector3F &from,
                             const utility::math::Vector3F &to,
                             const Style &style);
        PrimitiveId drawBox(const utility::math::Vector3F &center,
                            const utility::math::Vector3F &halfExtents,
                            const utility::graphic::Color32Bit &color);
        void destroyPrimitive(PrimitiveId id);
        void clear();

        private:
        // ... registry, per-channel ids, last cursor position, view ...
    };
}   // namespace evan
```

Notes:

- `onEvent()` is a convenience for samples: it `dynamic_pointer_cast`s
  `MouseMotionEvent` (forwards to `setCursorPosition()`) and
  `HandMotionEvent` (forwards to `setHandRay()` on the matching channel).
  Applications that already decode events can call the two setters directly.
- `Engine` is held by reference. `DebugRenderer` must be constructed **after**
  the engine and destroyed **before** it, which the natural declaration order
  in `main()` guarantees.
- The class never touches Vulkan types; its only GPU operations are
  `Engine::addMesh`, `Engine::setObjectTransform` and `Engine::removeObject`.
- `Engine` grants `friend class DebugRenderer;` in its private section so the
  one-time instance-input validation in §5.7 can read the resource manager
  without adding a public method. That friend declaration is the *only* line
  the engine gains for this feature.

### 5.2 Primitive model: local-space geometry + transform

Each shape is generated **once** at unit size:

| Shape | Local geometry | Transform |
| ----- | -------------- | --------- |
| Ray / line | cylinder, radius `1`, base at `(0,0,0)`, tip at `(0,0,1)` | `translate(origin) * mat4_cast(rotation(+Z, dir)) * scale(radius, radius, length)` |
| Box | cube in `[-0.5, +0.5]^3` | `translate(center) * scale(2 * halfExtents)` |

To keep the visual identical to today's ray, `makeUnitRayMesh()` uses 16
segments around the axis and the same open-tube topology as
`RayF::convertToMesh(10.0f, 0.01f, 16, ...)`. Only the size changes: it is now
`1` unit long with radius `1`, and `Style::length` / `Style::radius` reproduce
`10.0f` / `0.01f` through the transform.

Deriving the transform (pure math, no Vulkan):

```cpp
std::optional<glm::mat4> rayTransform(const utility::graphic::RayF &ray,
                                      float radius, float length)
{
    if (!(length > 0.0f) || !(radius > 0.0f)) return std::nullopt;

    const auto direction = ray.getDirection();
    const glm::vec3 dir(direction.x, direction.y, direction.z);
    if (!(glm::dot(dir, dir) > 0.0f)) return std::nullopt;  // zero / NaN

    const glm::vec3 axis = glm::normalize(dir);
    const auto origin   = ray.getOrigin();
    const glm::mat4 rotation =
        glm::mat4_cast(glm::rotation(glm::vec3(0.0f, 0.0f, 1.0f), axis));

    return glm::translate(glm::mat4(1.0f),
                          glm::vec3(origin.x, origin.y, origin.z))
        * rotation * glm::scale(glm::mat4(1.0f),
                                glm::vec3(radius, radius, length));
}
```

`glm::rotation` needs `<glm/gtx/quaternion.hpp>`; `GLM_ENABLE_EXPERIMENTAL` is
already a public compile definition of the `evan` target. If the GTX
dependency is undesirable, the same rotation can be built from
`glm::cross`/`glm::dot` in a few lines; the point is that it is computed on the
CPU and never written into a vertex buffer.

A line is the same unit cylinder with `length = distance(from, to)` and a
direction of `to - from`. A box reuses the cube. Baked radius/length stay `1`
so that one mesh serves every ray, colour aside.

### 5.3 Colours and pipeline choice

- Colour is written into the vertices (`VertexF::setColor`) because
  `mesh.frag` outputs `fragColor`. The renderer's hard-coded white fragment
  push constant is not used by that shader, and wiring a per-object colour
  through push constants is out of scope.
- **Decided: arbitrary colours are baked into the mesh.** There is no fixed
  palette. One mesh is generated per `(shape, colour)` pair, and
  `GeometryCache` shares the GPU buffers between primitives with identical
  content, so the common case (several green rays) costs one buffer set. The
  cache grows per distinct colour/shape actually used, which is bounded by the
  application's debug colours and is the accepted trade-off for an
  unrestricted API.
- Primitives are drawn with `engine.addMesh(mesh, "mesh_material", "mesh")`
  for the reason in §2.3. The mesh shader has no texture dependency, so the
  material's texture is bound but unused.
- Debug geometry is opaque and depth-tested. That matches today's ray. Alpha
  blending would require an alpha material variant and is a non-goal.

### 5.4 Lifecycle

```mermaid
sequenceDiagram
    participant App
    participant Engine
    participant Debug as DebugRenderer
    participant Renderer

    App->>Engine: setEventCallback(...)
    App->>Debug: DebugRenderer(engine)

    loop each frame
        App->>Engine: update()
        App->>Debug: beginFrame(engine.getView())
        Debug->>Engine: setObjectTransform(cursorId, rayTransform)
        App->>Engine: render()
        Engine->>Renderer: drawFrame()
        Renderer-->>Renderer: upload instance matrix, draw
        App->>Engine: pollEvents()
        Engine-->>App: MouseMotionEvent / HandMotionEvent
        App->>Debug: onEvent(event)
        Debug->>Engine: setObjectTransform(handId, rayTransform)
        App->>Debug: endFrame()
    end
```

Properties:

- **First use** of a channel (cursor or a hand) creates one mesh/object. The
  cursor primitive appears on the first `MouseMotionEvent`, matching today's
  behaviour; a scene where the pointer never moves still draws no ray.
- **Every later update** is a `glm::mat4` write on the object; the renderer
  uploads it into the frame's instance buffer as it already does for every
  scene object.
- **No `addMesh`, no `updateMeshes`, no `removeObject`** in the steady state.
- `setEnabled(false)` releases every engine object but keeps its descriptor
  (shape, colour, last transform); `setEnabled(true)` recreates them from
  those descriptors, so primitives created through `draw*` come back too.
  `clear()` forgets them permanently.
- The cursor ray is recomputed in `beginFrame()` from the most recent cursor
  position and the view that `render()` is about to use, so it does not trail
  one frame behind camera rotation. Hand aims are independent of the view and
  are applied as soon as the event is dispatched.

### 5.5 Frame-hook ordering (why `beginFrame` sits where it does)

The samples run:

```cpp
engine.update();     // applies events captured by the previous pollEvents()
engine.render();     // records and presents
engine.pollEvents(); // captures events, dispatches them to the callback
```

`beginFrame()` must run between `update()` and `render()`: `update()` has just
applied the queued camera movement, so the view is the one `render()` will
use. Events received by `pollEvents()` update the stored cursor position and
hand transforms for the next iteration. This is the same one-iteration input
latency the engine already has; the *visualisation* stays aligned with the
view because it is recomputed at draw time.

### 5.6 Pooling and transient primitives

Phase 1 needs only four persistent primitives (cursor + two hands + spare).
`drawRay`/`drawLine`/`drawBox` still return a `PrimitiveId` so callers can
retarget or destroy them, and phase 2 can add a frame-scoped pool behind the
same API:

- a pool keyed by `(shape, colour)`, each slot holding an object id and the
  frame it was last used;
- `beginFrame()` resets the per-pool cursor;
- `endFrame()` removes slots unused for `N` frames (hysteresis), so a stable
  number of debug primitives costs nothing after the first frames.

This keeps the "no allocation while drawing" rule for fixed debug overlays.
A per-object `visible` flag on `RenderObject` (one boolean and one `return` in
`Renderer`'s flatten loop) is deliberately deferred: it changes
`RenderObject`'s layout and is only worth it if transient debug drawing shows
up in profiling.

### 5.7 Guardrails

| Condition | Response |
| --------- | -------- |
| Zero-length / zero-direction / NaN ray | `rayTransform` returns `std::nullopt`; the primitive keeps its previous transform and a rate-limited warning is logged once. |
| `viewPointToRay()` throws (cursor outside viewport) | same `try/catch` shape as today: log and keep the previous ray. |
| Debug material or its shader cannot be resolved | checked once when the first primitive is created; log an error and create no primitive. A missing debug asset must not throw out of the frame loop. |
| Debug material's shader ignores instance inputs | checked once when the first primitive is created; log an error explaining that the ray will not move and keep drawing at the origin, or fall back to CPU-transformed vertices. |
| `BUILD_DEBUG_RENDERER=OFF` | header emits `#error` if included; no debug symbols in the library. |
| `setEnabled(false)` | engine objects are released, descriptors kept for re-enable; event/frame hooks return immediately. |
| Engine destroyed first | `DebugRenderer` must not outlive the engine; documented on the constructor and enforced by declaration order in samples. |

**Decided: use a `friend` declaration and keep the public API unchanged.**

`Engine` gains exactly one line in its private section:

```cpp
// headers/evan/Engine.hpp, private section
friend class DebugRenderer;
```

When the first primitive is created, `DebugRenderer` resolves the material and
its shader directly instead of going through a new `Engine` method:

```cpp
// Inside DebugRenderer — allowed by the friend declaration.
// getMaterialID() registers the built-in material on first use, so it must
// run before sync(); otherwise the material would not be synchronized yet.
const uint32_t materialID =
    _engine._ressourceProvider->getMaterialID("mesh_material");
_engine._ressourceManager->sync();

const auto material = _engine._ressourceManager->getMaterial(materialID);
const auto shader   = material
    ? _engine._ressourceManager->getShader(material->getShaderID())
    : nullptr;

if (!shader || !shader->declaresInstanceInputs()) {
    // Log once: this application's mesh shader ignores the instance matrix,
    // so the debug transform will have no visible effect.
}
```

Every accessor in that chain already exists and is public on its own class:
`RessourceProvider::getMaterialID()`, `RessourceManager::getMaterial()`,
`GPUMaterial::getShaderID()`, `RessourceManager::getShader()` and
`GPUShader::declaresInstanceInputs()`. The friend declaration therefore adds
no method, no member and no ABI change; it only avoids duplicating the chain
behind a new engine-level query.

The order above is not cosmetic. `getMaterialID()` is what registers the
built-in `mesh_material` and its texture, and `RessourceManager::sync()` only
uploads what the provider already contains; syncing first leaves the material
missing. `getMaterialID()` can also throw when the default texture asset is
absent, which is why the check runs inside the renderer's one-time guard and
turns a failure into "no debug primitive" instead of a frame-loop exception.

Consequences to keep in mind:

- `DebugRenderer` may touch `Engine::_ressourceProvider`, `_ressourceManager`
  and, if ever needed, `_renderer`; it must not touch `_swapchainContext` or
  platform state.
- The friend declaration introduces the name `DebugRenderer` in `Engine.hpp`.
  No include is added, so `Engine` still does not depend on the debug header at
  compile time.
- The access is one-way and documented here; if more debug features need engine
  internals later, that is the signal to introduce a proper interface rather
  than widening the friend access.

---

## 6. Engine cleanup (diff-level plan)

### 6.1 `headers/evan/Engine.hpp`

- Remove the `_debugRayObjectID` member and its documentation block from the
  protected member section.
- Remove the `updateDebugRay()` declaration and documentation.
- Remove the `handleHandMotionEvent()` declaration.
- Add `friend class DebugRenderer;` to the private section. This is the only
  line the feature adds to `Engine.hpp`.
- Update the `handleMouseMotionEvent()` documentation: it now only rotates the
  camera.
- No other public signature changes.

### 6.2 `sources/Engine.cpp`

`handleViewportInput()`: delete the `HandMotionEvent` branch entirely. The
remaining branches are keyboard, mouse button, mouse motion, thumb stick.

```diff
-		if (auto handMotionEvent =
-				std::dynamic_pointer_cast<utility::event::HandMotionEvent>(
-					event)) {
-			handleHandMotionEvent(handMotionEvent, position, orientation,
-								  100.0f, 0.1f, _deltaTime);
-			continue;
-		}
```

`handleMouseMotionEvent()`: delete the ray computation and the debug call; the
function keeps the camera rotation.

```diff
 	auto currentPosition = mouseMotionEvent->getPosition();
-	utility::graphic::RayF ray;
-
-	try {
-		ray = getView().viewPointToRay(currentPosition);
-	} catch (const std::out_of_range &exception) {
-		this->getLogger().warning()
-			<< "MouseButton::update: " << exception.what();
-		return;
-	}
-
-	updateDebugRay(ray);
-
 	if (!isRightMouseButtonPressed) {
 		return;
 	}
```

Delete `handleHandMotionEvent()` and `updateDebugRay()` definitions in full.

### 6.3 Cleanup

- `<limits>` becomes unused in both files: its only uses are the debug member
  default and the sentinel check in `updateDebugRay()`. Remove the include
  from `headers/evan/Engine.hpp` and `sources/Engine.cpp`.
- `std::out_of_range` disappears from the catch block, but
  `getView()` still throws `std::runtime_error`. `Engine.cpp` currently relies
  on a transitive `<stdexcept>` include; adding the include explicitly is a
  harmless cleanup that belongs to this change.
- `clang-format` the two files.

### 6.4 Cost of removing the ray from `Engine`

| Behaviour | Before | After (debug renderer enabled in samples) |
| --------- | ------ | ----------------------------------------- |
| Mouse motion event | ray mesh rebuilt + `updateMeshes` | one `glm::mat4` write in `DebugRenderer` |
| Hand motion event | ray mesh rebuilt + `updateMeshes` | one `glm::mat4` write; handler deleted from `Engine` |
| No mouse/hand input | nothing | nothing |
| `BUILD_DEBUG_RENDERER=OFF` | ray still drawn | no debug code path at all |

---

## 7. Application wiring (before / after)

### 7.1 Before (today)

```cpp
evan::Engine engine(ressourceProvider, platform);

while (!platform->shouldClose()) {
    engine.update();     // handleViewportInput() updates the debug ray
    engine.render();
    engine.pollEvents();
}
```

### 7.2 After

```cpp
evan::Engine engine(ressourceProvider, platform);

#ifdef EVAN_HAS_DEBUG_RENDERER
evan::DebugRenderer debug(engine);   // optional, build-gated
engine.setEventCallback(
    [&debug](std::shared_ptr<utility::event::Event> &event) {
        debug.onEvent(event);
    });
#endif

while (!platform->shouldClose()) {
    engine.update();
#ifdef EVAN_HAS_DEBUG_RENDERER
    debug.beginFrame(engine.getView());   // retarget the cursor ray
#endif
    engine.render();
    engine.pollEvents();                 // feeds debug.onEvent()
#ifdef EVAN_HAS_DEBUG_RENDERER
    debug.endFrame();                    // expire transient primitives
#endif
}
```

The guards keep `BUILD_EXAMPLES=ON` working with
`-DBUILD_DEBUG_RENDERER=OFF`: the samples then build exactly as before the
feature existed, without the ray.

The samples do not repeat that block. The desktop and OpenXR Linux examples run
the loops of `examples/common` (`base`, `poc`, `xr-linux`), so the wiring lives
once, in `evan::examples::runMainLoop()`:

```cpp
// examples/common/sources/MainLoop.cpp
#ifdef EVAN_HAS_DEBUG_RENDERER
    evan::DebugRenderer debugRenderer(engine);

    engine.setEventCallback(
        [&debugRenderer](std::shared_ptr<utility::event::Event> &event) {
            debugRenderer.onEvent(event);
        });
#endif
```

`stress` keeps its own loop because it times each frame: it creates no
renderer, so the green ray is absent from its measurements, which is itself a
reason the feature must be switchable at runtime. `xr-android` keeps its own
loop too (the Gradle entry point owns the lifecycle) and carries the block
above.

Because the wiring sits behind `common/`, the examples stay free of `#if`
guards and of any debug include; `runMainLoop()` simply has no renderer when
the module is off, and the rest of the loop is unchanged.

### 7.3 Dedicated example

[`examples/debug`](../examples/debug) is the walkthrough for the API. It builds
on macOS, Linux and Windows from one source and demonstrates:

- a reference cube plus `drawBox()`, three `drawLine()` axis markers and a
  static `drawRay()` — each created once and placed by a transform;
- the automatic cursor ray fed from the event callback;
- the runtime toggle: **Space** calls `setEnabled()`, which releases the engine
  objects but keeps the primitive descriptors, so re-enabling restores the
  box, lines and ray without re-issuing the draw calls.

The example is configured only when `BUILD_DEBUG_RENDERER` is on, and is
documented in `examples/README.md`. It runs its own loop rather than calling
`runMainLoop()`: it needs the `DebugRenderer` handle for the **Space** toggle,
which the shared loop keeps private.

---

## 8. Build system changes

### 8.1 Root `CMakeLists.txt`

```cmake
option(BUILD_DEBUG_RENDERER "Build the optional debug renderer" ON)
```

**Decided: default `ON`.** It preserves the current out-of-the-box behaviour
(the samples keep drawing the ray) and keeps `ctest` coverage of the geometry
helpers. Release packaging passes `-DBUILD_DEBUG_RENDERER=OFF`.

In the target configuration block:

```cmake
if(BUILD_DEBUG_RENDERER)
    target_sources(${PROJECT_NAME} PRIVATE ${EVAN_SOURCES_DEBUG})
    target_compile_definitions(${PROJECT_NAME} PUBLIC EVAN_HAS_DEBUG_RENDERER=1)
endif()
```

The definition is `PUBLIC` so consumers (samples, tests, downstream projects)
can use the header and check the macro. It is the only interface-wide effect.

### 8.2 `cmake/Sources.cmake`

Add a separate conditional list next to the existing ones:

```cmake
# Optional debug renderer. Compiled only when BUILD_DEBUG_RENDERER is ON.
set(EVAN_SOURCES_DEBUG
    sources/DebugGeometry.cpp
    sources/DebugRenderer.cpp
)
```

Do not append these to `EVAN_SOURCES_COMMON`: the common list must stay
unconditional.

### 8.3 `tests/CMakeLists.txt`

```cmake
if(BUILD_DEBUG_RENDERER)
    list(APPEND TEST_SOURCES sources/test_debug_renderer.cpp)
endif()
```

No new dependency, no new toolchain requirement, no change to the
platform/backend validation logic. Both `BUILD_FOR_GLFW` and `BUILD_FOR_OPENXR`
build the module because it contains no platform code.

### 8.4 Install

`install(DIRECTORY ${HEADERS_DIR}/ ...)` already installs every header, so
`DebugRenderer.hpp`/`DebugGeometry.hpp` ship automatically. The exported target
carries `EVAN_HAS_DEBUG_RENDERER` when the option is on, so installed consumers
see a consistent configuration.

---

## 9. Testing plan

The engine's tests do not create a Vulkan device, so the tests cover the CPU
half of the feature. The GPU half is exercised by the samples.

### 9.1 New `tests/sources/test_debug_renderer.cpp`

Test the pure helpers in `DebugGeometry` (same `TEST_F`-free `TEST` style used
by `test_instance_transforms.cpp`):

1. `makeUnitRayMesh()` produces a non-empty mesh whose positions span
   `z ∈ [0,1]` and `x² + y² ≈ 1` at the base, with every vertex carrying the
   requested colour.
2. `makeUnitBoxMesh()` positions every vertex at ±0.5 on each axis.
3. `rayTransform()` maps local `(0,0,0)` to the ray origin and
   `(0,0,1)` to `origin + normalize(direction) * length`.
4. `rayTransform()` with radius `r` maps `(1,0,0)` to a point `r` away from the
   axis.
5. `rayTransform()` returns `std::nullopt` for zero length, zero direction and
   NaN components (no NaNs escape into a transform).
6. `lineTransform(a, b)` maps `(0,0,0)` to `a` and `(0,0,1)` to `b`.
7. `boxTransform(center, halfExtents)` maps `(±0.5, ±0.5, ±0.5)` to
   `center ± halfExtents`.
8. A colour/geometry cache test: two calls with the same shape and colour
   produce equal `Mesh` objects (which is what lets `GeometryCache` share
   buffers).

### 9.2 Existing tests

- `test_instance_transforms.cpp` already pins the transform path; it should
  keep passing untouched.
- `test_engine.cpp` and the other engine tests do not reference the debug ray
  (verified), so removing it should not require edits.

### 9.3 Sample-level checks (manual / CI smoke)

- Desktop: move the pointer without dragging → green ray follows the cursor.
- Desktop: drag with the right button → camera rotates and the ray stays
  aligned with the cursor.
- OpenXR: move a hand → the corresponding ray follows the aim; the view-offset
  application is unchanged because it happens in `pollEvents()` before
  dispatch.
- `debug.setEnabled(false)` → the ray disappears; enabling it again restores it
  without a per-frame recreate.

---

## 10. Affected modules

Only the modules below actually change. The issue's checklist is reproduced to
make the "no" answers explicit.

| Module area | Impact | Details |
| ----------- | ------ | ------- |
| **Evan** (public API) | low | one new optional class/header; private members removed from `Engine` |
| **Engine** | medium | debug ray, debug member and the hand-motion handler removed; input path simplified; one `friend class DebugRenderer;` added to the private section |
| **Platform (GLFW / OpenXR)** | none | `pollEvents()` and the view-offset logic are untouched; backends are unaware of the feature |
| **Renderer** | none | transform path already exists; the instance-input capability is read through the `Engine` friend access (§5.7), not through a new `Renderer` method |
| **Device / DeviceContext** | none | geometry cache and buffer lifetime unchanged |
| **Swapchain / Swapchain Context** | none | irrelevant to debug geometry |
| **Event** | none | only consumes existing `MouseMotionEvent` / `HandMotionEvent` |
| **Guillaume** | none | no dependency on evan debug code |
| **ECS / Systems / Components** | none | out of scope |
| **Utility (`utility::graphic`, `utility::event`)** | read-only | `RayF`, `ViewF`, `Mesh`, `VertexF`, event types are consumed; no changes upstream |
| **Math** | none | uses existing `glm` aliases |
| **Logger** | none | uses the existing `Loggable` pattern for the new class |
| **Utils / FileSystem** | none | — |
| **Build files** | low | new option, conditional source list, conditional test, public define |
| **Samples** | low | construct the renderer and forward events (8 entry points, including the Android OpenXR app) |
| **Docs** | low | this document; `ARCHITECTURE.md`/`GETTING_STARTED.md` only once implemented |

---

## 11. Behavioural compatibility and conflicts

### 11.1 `ubo.model` is not the transform channel

`Renderer::updateUniformBuffer()` keeps `ubo.model = glm::mat4(1.0f)`. That is
intentional: object placement is carried by the per-view instance buffer.
Anyone implementing this design must not "fix" the UBO to carry the model
matrix — doing so would double-apply transforms for shaders that declare both
(`mesh.vert` multiplies `ubo.model * instanceModel`).

### 11.2 Shader capability is the real constraint

The only reason the current ray cannot simply be transformed is that it draws
through `default.vert`, which does not declare the instance matrix (§2.3).
Switching to the `mesh` pipeline is the whole "per-object transform" work. A
new push constant, a per-object UBO, or a dynamic descriptor would all be
larger changes with no benefit.

The renderer's run-merging rule already refuses to merge draws whose shader
ignores instance inputs, so mixing debug and scene geometry cannot corrupt
positions.

### 11.3 Geometry cache sharing

Because primitives are unit-sized and identical per `(shape, colour)`, several
debug objects share one `GPUMesh`. `RenderObject` stores the transform on the
object (not only on the mesh) precisely so that sharing is safe. Do not call
`GPUMesh::setTransform()` directly from `DebugRenderer`; go through
`Engine::setObjectTransform()`.

### 11.4 Culling and bounds

`Renderer` transforms each mesh's local AABB by the object matrix before
culling and depth sorting. A unit ray scaled by `(r, r, L)` therefore culls
correctly, and a very long ray gets a large bound as expected. No renderer
change is needed.

One interaction to document: `Renderer::setMaxDrawDistance()` (default `0`,
disabled) culls any draw whose bounds are farther than the limit. A 10-unit
debug ray in a scene with a short draw distance would be culled like any other
geometry. This matches today (the ray already goes through the same culling),
but `DebugRenderer` should say so and make the ray length configurable.

### 11.5 Timing and input capture

- The debug feature no longer participates in `handleViewportInput()`, so
  `setShouldCaptureViewportInput(false)` no longer affects debug drawing. That
  is desirable: debug visualization is an application choice, not engine input
  state.
- The application callback still receives events while viewport capture is on,
  so samples keep working without changing the capture policy.
- If the app never calls `pollEvents()`, the debug renderer simply receives no
  events; the hand ray then never appears, which is the natural consequence.

### 11.6 Build matrix

The module is platform-neutral and is compiled in both backend configurations.
`BUILD_DEBUG_RENDERER` is orthogonal to `BUILD_FOR_*`; no validation rule is
added. Turning the option off must keep both backends building (the only
effect is fewer sources and no define).

### 11.7 Public/ABI surface

- Removing private members from `Engine` changes its layout. The library is
  consumed as source/static in this repository; the change is still worth a
  version bump and a note in the PR, but no virtual methods are added or
  removed.
- `DebugRenderer` is a new type; nothing existing changes shape.
- If the optional visibility flag is added later, `RenderObject`'s layout
  changes; that is why it is deferred and called out separately.

---

## 12. Risks and mitigations

| Risk | Likelihood | Mitigation |
| ---- | ---------- | ---------- |
| Debug ray invisible or stuck at the origin because the app's `mesh` shader ignores instance inputs | medium | one-time `declaresInstanceInputs()` check with an explicit error log; samples already ship a compliant `mesh.vert` |
| Samples lose the ray because their event callback is not wired | high if forgotten | update all eight sample entry points in the same change; manual checks in §9.3 |
| A primitive is created per event by mistake | medium | keep `addMesh` confined to `ensurePrimitive()`; code review against the "no add/remove in update" rule; log object creation at debug level |
| One-frame lag between camera and cursor ray | low | compute the cursor ray in `beginFrame()` from the view that `render()` uses |
| Debug draws leak into performance measurements | medium | `setEnabled(false)` in `GLFW-stress`; document it in `docs/STRESS_TESTING.md` when implemented |
| `Engine` still grows debug concepts back | low | layer rule in §4.2: `Engine` must not include `DebugRenderer.hpp`; enforce in review |
| `DebugRenderer` outlives `Engine` | low | constructor documents the order; samples declare it after the engine |

---

## 13. Phased rollout and acceptance criteria

### Phase 1 — core decoupling (landed)

1. Add `DebugGeometry` (pure builders/transforms) and `DebugRenderer` behind
   `BUILD_DEBUG_RENDERER`.
2. Implement persistent cursor/hand rays with `setObjectTransform`.
3. Delete the debug ray from `Engine`.
4. Wire the samples.
5. Tests from §9.1.

Steps 1–4 must land in the same pull request: landing the `Engine` removal
alone would make the ray disappear from every sample until the new wiring
arrives.

**Acceptance**

- No `addMesh`/`removeObject` call is made while the cursor or a hand moves
  (verified with a draw-log or a counter in the debug path).
- The ray follows the cursor and both hand aims on GLFW and OpenXR.
- `BUILD_DEBUG_RENDERER=OFF` builds both backends; the ray is absent.
- `setEnabled(false)` removes the ray and `setEnabled(true)` restores it.
- `ctest` passes, including the new geometry tests.

### Phase 2 — primitives and pooling (optional, separate PR)

1. Implement `drawLine`/`drawBox` through the pool with usage hysteresis.
2. Add transient lifetime handling in `endFrame()`.
3. Add a sample that draws a box and a few lines.

**Acceptance:** a stable number of transient primitives causes no allocation
after warm-up; a changing number only creates/removes when it changes.

### Phase 3 — visibility and overlay (only if justified)

1. Add `RenderObject::setVisible()` and skip invisible objects in the
   renderer's flatten loop.
2. Add a depth-test-off pipeline variant for always-on-top gizmos.

**Acceptance:** hiding a debug primitive costs no draw and no
create/destroy; overlay content is not occluded by scene depth.

---

## 14. Rollback

The change is additive at the build level: deleting `DebugRenderer.*`,
`DebugGeometry.*`, the `BUILD_DEBUG_RENDERER` block and the sample wiring, and
restoring `Engine::updateDebugRay()` from version control returns the tree to
the short-term fix. No data format, resource layout or shader contract changes,
so there is no migration work.

---

## 15. Decisions and remaining open questions

### 15.1 Decisions taken

1. **Build default — `ON`.** The option stays enabled in this repository;
   release packaging turns it off explicitly with
   `-DBUILD_DEBUG_RENDERER=OFF` (§8.1).
2. **Colour storage — bake arbitrary colours into the meshes.** No fixed
   palette; the geometry cache grows per distinct `(shape, colour)` pair,
   which is the accepted cost of an unrestricted API (§5.3).
3. **Shader guard — `friend class DebugRenderer;` inside `Engine`.** The
   public API and ABI stay unchanged; `DebugRenderer` resolves
   `RessourceManager`/`GPUShader` directly for the one-time
   `declaresInstanceInputs()` check (§5.7).
4. **Name — `DebugRenderer`.** Mandated by the issue and used throughout this
   document. `DebugDraw`, `DebugGizmos` and `OverlayRenderer` were considered
   and rejected as suggesting a different scope.
5. **Runtime default — enabled.** `setEnabled(true)` matches the previous
   behaviour, so the samples keep the ray now that they wire the renderer.
   `GLFW-stress` disables it explicitly to keep measurements clean.

### 15.2 Remaining open questions

None for phase 1. Phase 2 (transient pool) and phase 3 (per-object visibility,
depth-test-free overlay) are described in §13 and need no decision before
they are scheduled.

---

## 16. Documentation checklist for the implementation PR

- [x] `docs/ARCHITECTURE.md` — optional debug module in the module layout and
      `BUILD_DEBUG_RENDERER` under *Build Variants*.
- [x] `docs/GETTING_STARTED.md` — `DebugRenderer` wiring in the minimal loop.
- [x] `docs/STRESS_TESTING.md` — note that `GLFW-stress` disables the debug
      renderer before measuring.
- [ ] `README.md` — only if the design docs list is considered a user-facing
      index; otherwise leave it to `docs/`.
- [x] `examples/debug` — dedicated walkthrough (box, lines, static ray,
      cursor ray, runtime toggle).
- [x] Doxygen comments on every public `DebugRenderer` member (the project
      builds with `WARN_IF_UNDOCUMENTED`).
- [x] `./scripts/run-clang-format.sh` and `ctest --output-on-failure` for the
      macOS GLFW configuration, with `BUILD_DEBUG_RENDERER` both `ON` (400
      tests) and `OFF` (390 tests). The OpenXR configuration was not built on
      this host.
