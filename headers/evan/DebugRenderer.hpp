/*
** ETIB PROJECT, 2026
** evan
** File description:
** DebugRenderer
*/

#pragma once

#ifndef EVAN_HAS_DEBUG_RENDERER
	#error "evan was built without BUILD_DEBUG_RENDERER"
#endif

#include "evan/Engine.hpp"

#include <utility/graphic/color.hpp>
#include <utility/graphic/mesh.hpp>
#include <utility/graphic/ray.hpp>
#include <utility/graphic/view.hpp>
#include <utility/math/vector.hpp>

#include <utility/event/event.hpp>
#include <utility/event/hand_event.hpp>
#include <utility/event/hand_motion_event.hpp>
#include <utility/event/mouse_motion_event.hpp>

#include <utility/logging/default_logger.hpp>
#include <utility/logging/loggable.hpp>

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>

namespace evan
{
	/**
	 * @brief Optional debug visualisation built on the engine's public API.
	 *
	 * `DebugRenderer` owns a small set of debug primitives (rays, lines and
	 * boxes). Each primitive is a unit mesh created once in local space and
	 * placed by a per-object model matrix, so moving a primitive is a matrix
	 * write and never a vertex-buffer update.
	 *
	 * The engine input path knows nothing about this class. Applications feed
	 * it the events they already receive (see `onEvent()`), and call
	 * `beginFrame()` between `Engine::update()` and `Engine::render()` so the
	 * cursor ray uses the view of the frame being drawn.
	 *
	 * The class is compiled only when `BUILD_DEBUG_RENDERER` is on. It must be
	 * constructed after the engine and destroyed before it.
	 */
	class DebugRenderer:
		protected utility::logging::Loggable<DebugRenderer,
											 utility::logging::DefaultLogger>
	{
		public:
		/**
		 * @brief Handle identifying a primitive owned by this renderer.
		 *
		 * `kInvalidPrimitive` is never a valid handle.
		 */
		using PrimitiveId = std::uint32_t;

		/**
		 * @brief Handle value that never identifies a primitive.
		 */
		static constexpr PrimitiveId kInvalidPrimitive = 0;

		/**
		 * @brief Persistent ray slots fed by input events.
		 */
		enum class RayChannel : std::uint8_t {
			Cursor,		 ///< Desktop cursor ray, recomputed from the view.
			LeftHand,	 ///< XR left-hand aim ray.
			RightHand	 ///< XR right-hand aim ray.
		};

		/**
		 * @brief Appearance of a ray or line primitive.
		 */
		struct Style {
			utility::graphic::Color32Bit color { 0, 255, 0, 255 };
			float radius = 0.01f;	 ///< Tube radius in world units.
			float length = 10.0f;	 ///< Ray length in world units.
		};

		/**
		 * @brief Constructs a debug renderer bound to an engine.
		 *
		 * @param engine Engine that owns the renderer and its objects. It
		 * must outlive this instance.
		 */
		explicit DebugRenderer(Engine &engine);

		/**
		 * @brief Removes every primitive still owned by this renderer.
		 *
		 * The engine must still be alive when this runs.
		 */
		~DebugRenderer();

		DebugRenderer(const DebugRenderer &)			= delete;
		DebugRenderer &operator=(const DebugRenderer &) = delete;
		DebugRenderer(DebugRenderer &&)					= delete;
		DebugRenderer &operator=(DebugRenderer &&)		= delete;

		/**
		 * @brief Enables or disables debug drawing.
		 *
		 * Disabling releases the GPU object of every primitive but keeps its
		 * descriptor (shape, colour, last transform); enabling recreates them
		 * from those descriptors. Every primitive is restored, including the
		 * ones created through `drawRay()`/`drawLine()`/`drawBox()`.
		 *
		 * @param enabled True to draw debug primitives, false to suspend them.
		 */
		void setEnabled(bool enabled);

		/**
		 * @brief Whether debug drawing is enabled.
		 */
		[[nodiscard]] bool isEnabled() const noexcept;

		/**
		 * @brief Number of primitives currently owned by this renderer.
		 */
		[[nodiscard]] std::size_t primitiveCount() const noexcept;

		/**
		 * @brief Feeds one application event.
		 *
		 * Mouse motion updates the stored cursor position; hand motion
		 * retargets the matching hand ray. Other events are ignored.
		 *
		 * @param event Event received by the application callback.
		 */
		void onEvent(const std::shared_ptr<utility::event::Event> &event);

		/**
		 * @brief Stores the cursor position used by the next `beginFrame()`.
		 *
		 * @param position Cursor position in viewport pixels.
		 */
		void setCursorPosition(const utility::math::Vector2F &position);

		/**
		 * @brief Sets the persistent ray of a hand channel.
		 *
		 * @param channel Hand channel; `RayChannel::Cursor` is ignored.
		 * @param ray World-space aim ray.
		 */
		void setHandRay(RayChannel channel, const utility::graphic::RayF &ray);

		/**
		 * @brief Updates the cursor ray from the view of the next frame.
		 *
		 * Call between `Engine::update()` and `Engine::render()`.
		 *
		 * @param view View the frame will be rendered with.
		 */
		void beginFrame(const utility::graphic::ViewF &view);

		/**
		 * @brief Ends the frame.
		 *
		 * Reserved for transient primitives; currently a no-op.
		 */
		void endFrame();

		/**
		 * @brief Creates a ray primitive with the default style.
		 *
		 * @param ray World-space ray.
		 * @return The new primitive, or `kInvalidPrimitive` when disabled or
		 * when the inputs are degenerate.
		 */
		PrimitiveId drawRay(const utility::graphic::RayF &ray);

		/**
		 * @brief Creates a ray primitive with an explicit style.
		 *
		 * @param ray World-space ray.
		 * @param style Appearance; `length` and `radius` come from here.
		 * @return The new primitive, or `kInvalidPrimitive` when disabled or
		 * when the inputs are degenerate.
		 */
		PrimitiveId drawRay(const utility::graphic::RayF &ray,
							const Style &style);

		/**
		 * @brief Creates a line primitive with the default style.
		 *
		 * @param from Line start in world space.
		 * @param to Line end in world space.
		 * @return The new primitive, or `kInvalidPrimitive` when disabled or
		 * when the line is degenerate.
		 */
		PrimitiveId drawLine(const utility::math::Vector3F &from,
							 const utility::math::Vector3F &to);

		/**
		 * @brief Creates a line primitive with an explicit style.
		 *
		 * @param from Line start in world space.
		 * @param to Line end in world space.
		 * @param style Appearance; `radius` comes from here.
		 * @return The new primitive, or `kInvalidPrimitive` when disabled or
		 * when the line is degenerate.
		 */
		PrimitiveId drawLine(const utility::math::Vector3F &from,
							 const utility::math::Vector3F &to,
							 const Style &style);

		/**
		 * @brief Creates a box primitive.
		 *
		 * @param center Box centre in world space.
		 * @param halfExtents Half size of the box on each axis.
		 * @param color Box colour.
		 * @return The new primitive, or `kInvalidPrimitive` when disabled or
		 * when a half extent is not strictly positive.
		 */
		PrimitiveId drawBox(const utility::math::Vector3F &center,
							const utility::math::Vector3F &halfExtents,
							const utility::graphic::Color32Bit &color);

		/**
		 * @brief Removes one primitive.
		 *
		 * @param id Primitive to remove; unknown handles are ignored.
		 */
		void destroyPrimitive(PrimitiveId id);

		/**
		 * @brief Removes every primitive owned by this renderer.
		 */
		void clear();

		protected:
		private:
		/**
		 * @brief Local geometry of a primitive.
		 */
		enum class Shape : std::uint8_t {
			Ray,	///< `makeUnitRayMesh()`
			Box		///< `makeUnitBoxMesh()`
		};

		/**
		 * @brief CPU description of one primitive.
		 *
		 * The descriptor outlives a disable/enable cycle: only the engine
		 * object is released, so the primitive can be recreated at its last
		 * transform without the caller re-issuing it.
		 */
		struct Primitive {
			std::size_t objectID =
				0;	  ///< 0 while the primitive is suspended.
			Shape shape = Shape::Ray;
			utility::graphic::Color32Bit color { 0, 255, 0, 255 };
			glm::mat4 transform = glm::mat4(1.0f);
		};

		static constexpr std::size_t kRayChannelCount = 3;

		/**
		 * @brief Creates the engine object for a unit primitive.
		 * @param shape Local geometry to draw.
		 * @param color Vertex colour.
		 * @return The new primitive, or `kInvalidPrimitive` on failure.
		 */
		PrimitiveId createPrimitive(Shape shape,
									const utility::graphic::Color32Bit &color);

		/**
		 * @brief Retargets a primitive to a ray.
		 * @param id Primitive to move.
		 * @param ray World-space ray.
		 * @param radius Tube radius.
		 * @param length Tube length.
		 */
		void applyRay(PrimitiveId id, const utility::graphic::RayF &ray,
					  float radius, float length);

		/**
		 * @brief Writes a model matrix to a primitive and remembers it.
		 * @param id Primitive to move.
		 * @param transform Model matrix.
		 */
		void applyTransform(PrimitiveId id, const glm::mat4 &transform);

		/**
		 * @brief Creates the engine object of a primitive if it has none.
		 * @param primitive Primitive to materialize.
		 * @return True when the primitive has a live engine object.
		 */
		bool ensureObject(Primitive &primitive);

		/**
		 * @brief Releases the engine object of a primitive.
		 * @param primitive Primitive to suspend.
		 */
		void releaseObject(Primitive &primitive);

		/**
		 * @brief Returns the cached unit mesh for a shape and colour.
		 * @param shape Local geometry.
		 * @param color Vertex colour.
		 * @return The mesh, created on first use.
		 */
		[[nodiscard]] const utility::graphic::Mesh &
			meshFor(Shape shape, const utility::graphic::Color32Bit &color);

		/**
		 * @brief Resolves the primitive handle of a channel.
		 * @param channel Channel to resolve.
		 * @return The handle, indexed by the channel value.
		 */
		[[nodiscard]] PrimitiveId &
			channelPrimitive(RayChannel channel) noexcept;

		/**
		 * @brief Checks once that the debug pipeline is usable.
		 *
		 * The debug material's vertex shader must declare the per-instance
		 * model matrix, otherwise the renderer uploads the transform but the
		 * shader ignores it. The check is logged once, not per primitive.
		 *
		 * @return True when the material and its shader resolved; false when
		 * the debug material cannot be used, in which case no primitive is
		 * created.
		 */
		[[nodiscard]] bool validatePipelineOnce();

		/**
		 * @brief Packs a colour into a mesh-cache key.
		 * @param color Colour to pack.
		 * @return RGBA packed into 32 bits.
		 */
		[[nodiscard]] static std::uint32_t
			colorKey(const utility::graphic::Color32Bit &color) noexcept;

		/**
		 * @brief Engine that owns the render objects.
		 */
		Engine &_engine;

		/**
		 * @brief Whether debug drawing is currently enabled.
		 */
		bool _enabled = true;

		/**
		 * @brief Whether the pipeline capability check already ran.
		 */
		bool _pipelineChecked = false;

		/**
		 * @brief Result of the pipeline capability check.
		 *
		 * False when the debug material or its shader could not be resolved,
		 * in which case creating primitives is pointless.
		 */
		bool _pipelineUsable = false;

		/**
		 * @brief Whether the last cursor conversion failed.
		 *
		 * Used to log the out-of-viewport warning once instead of every
		 * frame.
		 */
		bool _cursorOutsideViewport = false;

		/**
		 * @brief Next primitive handle to hand out.
		 */
		PrimitiveId _nextPrimitiveId = 1;

		/**
		 * @brief Primitives currently registered with the engine.
		 */
		std::map<PrimitiveId, Primitive> _primitives;

		/**
		 * @brief Engine object of the persistent ray of each channel.
		 */
		std::array<PrimitiveId, kRayChannelCount> _channels {};

		/**
		 * @brief Last cursor position received, if any.
		 */
		std::optional<utility::math::Vector2F> _cursorPosition;

		/**
		 * @brief Unit meshes, cached per shape and colour.
		 */
		std::map<std::pair<Shape, std::uint32_t>, utility::graphic::Mesh>
			_meshCache;

		/**
		 * @brief Appearance of the persistent channel rays.
		 */
		Style _channelStyle;
	};
}	 // namespace evan
