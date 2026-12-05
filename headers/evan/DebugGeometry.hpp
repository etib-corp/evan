/*
** ETIB PROJECT, 2026
** evan
** File description:
** DebugGeometry
*/

#pragma once

#ifndef EVAN_HAS_DEBUG_RENDERER
	#error "evan was built without BUILD_DEBUG_RENDERER"
#endif

#include <utility/graphic/color.hpp>
#include <utility/graphic/mesh.hpp>
#include <utility/graphic/ray.hpp>
#include <utility/math/vector.hpp>

#include <glm/glm.hpp>

#include <optional>

/**
 * @brief Debug geometry helpers.
 *
 * These are the CPU half of the optional debug renderer: they build the unit
 * primitives once and derive the model matrix that places one of them in the
 * world, so no vertex data has to be rewritten when a debug primitive moves.
 *
 * The helpers are pure: they never touch Vulkan and are therefore covered by
 * the unit tests. Only the module built with `BUILD_DEBUG_RENDERER` compiles
 * them.
 */
namespace evan
{
	/**
	 * @brief Number of segments around the debug ray tube.
	 *
	 * Matches the visual of the previous
	 * `RayF::convertToMesh(10.0f, 0.01f, 16, ...)` world-space ray.
	 */
	inline constexpr int kDebugRaySegments = 16;

	/**
	 * @brief Builds a unit ray tube in local space.
	 *
	 * The tube has radius `1`, starts at `(0, 0, 0)` and ends at
	 * `(0, 0, 1)`, with no caps. A ray or line transform scales it to the
	 * requested radius and length.
	 *
	 * @param color Colour written into every vertex.
	 * @param segments Segments around the axis; clamped to at least 3.
	 * @return The unit ray mesh.
	 */
	[[nodiscard]] utility::graphic::Mesh
		makeUnitRayMesh(const utility::graphic::Color32Bit &color,
						int segments = kDebugRaySegments);

	/**
	 * @brief Builds a unit cube in local space.
	 *
	 * The cube spans `[-0.5, +0.5]` on every axis, with outward-facing
	 * counter-clockwise triangles.
	 *
	 * @param color Colour written into every vertex.
	 * @return The unit box mesh.
	 */
	[[nodiscard]] utility::graphic::Mesh
		makeUnitBoxMesh(const utility::graphic::Color32Bit &color);

	/**
	 * @brief Derives the model matrix that places a unit ray mesh.
	 *
	 * The unit tube (radius `1`, length `1` along `+Z`) is scaled to
	 * `radius`/`length` first, then rotated onto the ray direction and
	 * translated to its origin.
	 *
	 * @param ray Ray to visualize.
	 * @param radius Tube radius in world units.
	 * @param length Tube length in world units.
	 * @return The model matrix, or `std::nullopt` when the inputs are
	 * degenerate (non-positive radius or length, zero direction, NaN).
	 */
	[[nodiscard]] std::optional<glm::mat4>
		rayTransform(const utility::graphic::RayF &ray, float radius,
					 float length);

	/**
	 * @brief Derives the model matrix that places a unit ray mesh as a line.
	 *
	 * @param from Line start in world space.
	 * @param to Line end in world space.
	 * @param radius Tube radius in world units.
	 * @return The model matrix, or `std::nullopt` for a degenerate line
	 * (zero length, non-positive radius, NaN).
	 */
	[[nodiscard]] std::optional<glm::mat4>
		lineTransform(const utility::math::Vector3F &from,
					  const utility::math::Vector3F &to, float radius);

	/**
	 * @brief Derives the model matrix that places a unit box mesh.
	 *
	 * @param center Box centre in world space.
	 * @param halfExtents Half size of the box on each axis.
	 * @return The model matrix, or `std::nullopt` when a half extent is not
	 * strictly positive or any component is NaN.
	 */
	[[nodiscard]] std::optional<glm::mat4>
		boxTransform(const utility::math::Vector3F &center,
					 const utility::math::Vector3F &halfExtents);
}	 // namespace evan
