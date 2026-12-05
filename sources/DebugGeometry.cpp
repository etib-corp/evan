/*
** ETIB PROJECT, 2026
** evan
** File description:
** DebugGeometry
*/

#include "evan/DebugGeometry.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float kPi = 3.14159265358979323846f;

	/**
	 * @brief Places a unit tube (radius 1, length 1 along +Z) on an axis.
	 *
	 * @param origin Tube base in world space.
	 * @param direction Axis direction; normalized when non-zero.
	 * @param radius Tube radius in world units.
	 * @param length Tube length in world units.
	 * @return The model matrix, or nullopt for a degenerate input.
	 */
	std::optional<glm::mat4> axisTransform(const glm::vec3 &origin,
										   const glm::vec3 &direction,
										   float radius, float length)
	{
		if (!(radius > 0.0f) || !(length > 0.0f)) {
			return std::nullopt;
		}

		const float squaredLength = glm::dot(direction, direction);
		if (!(squaredLength > 0.0f)) {
			return std::nullopt;
		}

		const glm::vec3 axis = direction * glm::inversesqrt(squaredLength);
		const glm::quat rotation =
			glm::rotation(glm::vec3(0.0f, 0.0f, 1.0f), axis);

		return glm::translate(glm::mat4(1.0f), origin)
			* glm::mat4_cast(rotation)
			* glm::scale(glm::mat4(1.0f), glm::vec3(radius, radius, length));
	}

}	 // namespace

utility::graphic::Mesh
	evan::makeUnitRayMesh(const utility::graphic::Color32Bit &color,
						  int segments)
{
	utility::graphic::Mesh mesh({}, {});

	const int count = std::max(3, segments);
	const glm::vec3 start(0.0f, 0.0f, 0.0f);
	const glm::vec3 end(0.0f, 0.0f, 1.0f);
	const glm::vec3 right(1.0f, 0.0f, 0.0f);
	const glm::vec3 up(0.0f, 1.0f, 0.0f);

	const auto addVertex = [&mesh, &color](const glm::vec3 &position,
										   const glm::vec3 &normal) {
		utility::graphic::VertexF vertex;
		vertex.setPosition(
			utility::graphic::PositionF(position.x, position.y, position.z));
		vertex.setNormal(
			utility::math::Vector3F { normal.x, normal.y, normal.z });
		vertex.setColor(color);
		mesh.addVertex(vertex);
	};

	for (int i = 0; i < count; ++i) {
		const float angle0 =
			2.0f * kPi * static_cast<float>(i) / static_cast<float>(count);
		const float angle1 =
			2.0f * kPi * static_cast<float>(i + 1) / static_cast<float>(count);

		const glm::vec3 offset0 =
			right * std::cos(angle0) + up * std::sin(angle0);
		const glm::vec3 offset1 =
			right * std::cos(angle1) + up * std::sin(angle1);

		const auto base = static_cast<uint32_t>(mesh.getVertices().size());

		addVertex(start + offset0, offset0);
		addVertex(start + offset1, offset1);
		addVertex(end + offset0, offset0);
		addVertex(end + offset1, offset1);

		mesh.addIndex(base + 0);
		mesh.addIndex(base + 1);
		mesh.addIndex(base + 2);
		mesh.addIndex(base + 2);
		mesh.addIndex(base + 1);
		mesh.addIndex(base + 3);
	}

	return mesh;
}

utility::graphic::Mesh
	evan::makeUnitBoxMesh(const utility::graphic::Color32Bit &color)
{
	utility::graphic::Mesh mesh({}, {});

	const glm::vec3 corners[] = {
		{ -0.5f, -0.5f, -0.5f },	// 0
		{ 0.5f, -0.5f, -0.5f },		// 1
		{ 0.5f, 0.5f, -0.5f },		// 2
		{ -0.5f, 0.5f, -0.5f },		// 3
		{ -0.5f, -0.5f, 0.5f },		// 4
		{ 0.5f, -0.5f, 0.5f },		// 5
		{ 0.5f, 0.5f, 0.5f },		// 6
		{ -0.5f, 0.5f, 0.5f }		// 7
	};

	for (const auto &corner: corners) {
		utility::graphic::VertexF vertex;
		const glm::vec3 normal = glm::normalize(corner);

		vertex.setPosition(
			utility::graphic::PositionF(corner.x, corner.y, corner.z));
		vertex.setNormal(
			utility::math::Vector3F { normal.x, normal.y, normal.z });
		vertex.setColor(color);
		mesh.addVertex(vertex);
	}

	// 12 triangles (36 indices), counter-clockwise as seen from outside.
	for (const uint32_t index: { 0u, 3u, 2u, 0u, 2u, 1u,		// back   (-Z)
								 4u, 5u, 6u, 4u, 6u, 7u,		// front  (+Z)
								 0u, 1u, 5u, 0u, 5u, 4u,		// bottom (-Y)
								 3u, 7u, 6u, 3u, 6u, 2u,		// top    (+Y)
								 0u, 4u, 7u, 0u, 7u, 3u,		// left   (-X)
								 1u, 2u, 6u, 1u, 6u, 5u }) {	// right  (+X)
		mesh.addIndex(index);
	}

	return mesh;
}

std::optional<glm::mat4> evan::rayTransform(const utility::graphic::RayF &ray,
											float radius, float length)
{
	const auto origin	 = ray.getOrigin();
	const auto direction = ray.getDirection();

	return axisTransform(glm::vec3(origin.x, origin.y, origin.z),
						 glm::vec3(direction.x, direction.y, direction.z),
						 radius, length);
}

std::optional<glm::mat4>
	evan::lineTransform(const utility::math::Vector3F &from,
						const utility::math::Vector3F &to, float radius)
{
	const glm::vec3 start(from.x, from.y, from.z);
	const glm::vec3 delta(to.x - from.x, to.y - from.y, to.z - from.z);
	const float length = glm::length(delta);

	if (!(length > 0.0f)) {
		return std::nullopt;
	}

	return axisTransform(start, delta / length, radius, length);
}

std::optional<glm::mat4>
	evan::boxTransform(const utility::math::Vector3F &center,
					   const utility::math::Vector3F &halfExtents)
{
	if (!(halfExtents.x > 0.0f) || !(halfExtents.y > 0.0f)
		|| !(halfExtents.z > 0.0f)) {
		return std::nullopt;
	}

	return glm::translate(glm::mat4(1.0f),
						  glm::vec3(center.x, center.y, center.z))
		* glm::scale(glm::mat4(1.0f),
					 glm::vec3(halfExtents.x * 2.0f, halfExtents.y * 2.0f,
							   halfExtents.z * 2.0f));
}
