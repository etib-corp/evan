/*
 Copyright (c) 2026 ETIB Corporation

 Permission is hereby granted, free of charge, to any person obtaining a copy of
 this software and associated documentation files (the "Software"), to deal in
 the Software without restriction, including without limitation the rights to
 use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
 of the Software, and to permit persons to whom the Software is furnished to do
 so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 SOFTWARE.
 */

#include <evan/DebugGeometry.hpp>

#include <utility/graphic/color.hpp>
#include <utility/graphic/mesh.hpp>
#include <utility/graphic/position.hpp>
#include <utility/graphic/ray.hpp>
#include <utility/math/vector.hpp>

#include <glm/glm.hpp>

#include <cmath>
#include <cstddef>
#include <limits>

#include <gtest/gtest.h>

namespace xider::tests
{
	namespace
	{
		constexpr float kEpsilon = 1e-4f;

		/**
		 * @brief Applies a model matrix to a point.
		 */
		glm::vec3 apply(const glm::mat4 &transform, const glm::vec3 &point)
		{
			return glm::vec3(transform * glm::vec4(point, 1.0f));
		}

		/**
		 * @brief Builds a world-space ray.
		 */
		utility::graphic::RayF makeRay(const glm::vec3 &origin,
									   const glm::vec3 &direction)
		{
			utility::graphic::RayF ray;

			ray.setOrigin(
				utility::graphic::PositionF(origin.x, origin.y, origin.z));
			ray.setDirection(utility::math::Vector3F { direction.x, direction.y,
													   direction.z });

			return ray;
		}
	}	 // namespace

	TEST(DebugGeometry, UnitRayMeshSpansOneUnitWithUnitRadius)
	{
		const utility::graphic::Color32Bit color(0, 255, 0, 255);
		const auto mesh = evan::makeUnitRayMesh(color);

		const auto &vertices = mesh.getVertices();

		ASSERT_FALSE(vertices.empty());
		ASSERT_EQ(vertices.size(),
				  static_cast<std::size_t>(evan::kDebugRaySegments) * 4u);
		ASSERT_EQ(mesh.getIndices().size(),
				  static_cast<std::size_t>(evan::kDebugRaySegments) * 6u);

		for (const auto &vertex: vertices) {
			const auto position = vertex.getPosition();
			const float z		= position.getZ();

			EXPECT_GE(z, -kEpsilon);
			EXPECT_LE(z, 1.0f + kEpsilon);

			const float radius = std::sqrt(position.getX() * position.getX()
										   + position.getY() * position.getY());

			EXPECT_NEAR(radius, 1.0f, kEpsilon);

			const auto vertexColor = vertex.getColor();
			EXPECT_EQ(vertexColor.getRed(), color.getRed());
			EXPECT_EQ(vertexColor.getGreen(), color.getGreen());
			EXPECT_EQ(vertexColor.getBlue(), color.getBlue());
			EXPECT_EQ(vertexColor.getAlpha(), color.getAlpha());
		}
	}

	TEST(DebugGeometry, UnitBoxMeshIsCenteredUnitCube)
	{
		const utility::graphic::Color32Bit color(255, 128, 0, 255);
		const auto mesh = evan::makeUnitBoxMesh(color);

		ASSERT_EQ(mesh.getVertices().size(), 8u);
		ASSERT_EQ(mesh.getIndices().size(), 36u);

		for (const auto &vertex: mesh.getVertices()) {
			const auto position = vertex.getPosition();

			EXPECT_NEAR(std::abs(position.getX()), 0.5f, kEpsilon);
			EXPECT_NEAR(std::abs(position.getY()), 0.5f, kEpsilon);
			EXPECT_NEAR(std::abs(position.getZ()), 0.5f, kEpsilon);
		}
	}

	TEST(DebugGeometry, RayTransformMapsUnitTubeOntoTheRay)
	{
		const auto transform = evan::rayTransform(
			makeRay({ 1.0f, 2.0f, 3.0f }, { 0.0f, 0.0f, 1.0f }), 0.5f, 4.0f);

		ASSERT_TRUE(transform.has_value());

		const glm::vec3 base = apply(*transform, { 0.0f, 0.0f, 0.0f });
		const glm::vec3 tip	 = apply(*transform, { 0.0f, 0.0f, 1.0f });
		const glm::vec3 rim	 = apply(*transform, { 1.0f, 0.0f, 0.0f });

		EXPECT_NEAR(base.x, 1.0f, kEpsilon);
		EXPECT_NEAR(base.y, 2.0f, kEpsilon);
		EXPECT_NEAR(base.z, 3.0f, kEpsilon);

		EXPECT_NEAR(tip.x, 1.0f, kEpsilon);
		EXPECT_NEAR(tip.y, 2.0f, kEpsilon);
		EXPECT_NEAR(tip.z, 7.0f, kEpsilon);

		// The unit radius is scaled by 0.5 on the plane perpendicular to the
		// axis: the point stays at the ray origin's z and moves 0.5 in x.
		EXPECT_NEAR(rim.x, 1.5f, kEpsilon);
		EXPECT_NEAR(rim.y, 2.0f, kEpsilon);
		EXPECT_NEAR(rim.z, 3.0f, kEpsilon);
	}

	TEST(DebugGeometry, RayTransformFollowsNonAxisAlignedDirection)
	{
		const auto transform = evan::rayTransform(
			makeRay({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }), 1.0f, 2.0f);

		ASSERT_TRUE(transform.has_value());

		const glm::vec3 tip = apply(*transform, { 0.0f, 0.0f, 1.0f });

		EXPECT_NEAR(tip.x, 2.0f, kEpsilon);
		EXPECT_NEAR(tip.y, 0.0f, kEpsilon);
		EXPECT_NEAR(tip.z, 0.0f, kEpsilon);
	}

	TEST(DebugGeometry, RayTransformHandlesTheOppositeDirection)
	{
		const auto transform = evan::rayTransform(
			makeRay({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }), 1.0f, 3.0f);

		ASSERT_TRUE(transform.has_value());

		const glm::vec3 tip = apply(*transform, { 0.0f, 0.0f, 1.0f });

		EXPECT_NEAR(tip.x, 0.0f, kEpsilon);
		EXPECT_NEAR(tip.y, 0.0f, kEpsilon);
		EXPECT_NEAR(tip.z, -3.0f, kEpsilon);
	}

	TEST(DebugGeometry, RayTransformRejectsDegenerateInputs)
	{
		const auto ray = makeRay({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f });

		EXPECT_FALSE(evan::rayTransform(ray, 0.0f, 1.0f).has_value());
		EXPECT_FALSE(evan::rayTransform(ray, 1.0f, 0.0f).has_value());
		EXPECT_FALSE(evan::rayTransform(ray, -1.0f, 1.0f).has_value());
		EXPECT_FALSE(evan::rayTransform(ray, 1.0f, -1.0f).has_value());

		const float nan	  = std::numeric_limits<float>::quiet_NaN();
		const auto nanRay = makeRay({ nan, 0.0f, 0.0f }, { nan, 0.0f, 1.0f });

		EXPECT_FALSE(evan::rayTransform(nanRay, 1.0f, 1.0f).has_value());
	}

	TEST(DebugGeometry, LineTransformMapsUnitTubeOntoTheEndpoints)
	{
		const utility::math::Vector3F from { -1.0f, 2.0f, 0.5f };
		const utility::math::Vector3F to { 3.0f, 2.0f, 0.5f };

		const auto transform = evan::lineTransform(from, to, 0.25f);

		ASSERT_TRUE(transform.has_value());

		const glm::vec3 start = apply(*transform, { 0.0f, 0.0f, 0.0f });
		const glm::vec3 end	  = apply(*transform, { 0.0f, 0.0f, 1.0f });

		EXPECT_NEAR(start.x, from.x, kEpsilon);
		EXPECT_NEAR(start.y, from.y, kEpsilon);
		EXPECT_NEAR(start.z, from.z, kEpsilon);

		EXPECT_NEAR(end.x, to.x, kEpsilon);
		EXPECT_NEAR(end.y, to.y, kEpsilon);
		EXPECT_NEAR(end.z, to.z, kEpsilon);
	}

	TEST(DebugGeometry, LineTransformRejectsDegenerateLines)
	{
		const utility::math::Vector3F point { 1.0f, 1.0f, 1.0f };

		EXPECT_FALSE(evan::lineTransform(point, point, 1.0f).has_value());
		EXPECT_FALSE(
			evan::lineTransform(point, { 2.0f, 1.0f, 1.0f }, 0.0f).has_value());
	}

	TEST(DebugGeometry, BoxTransformMapsUnitCubeOntoTheBox)
	{
		const utility::math::Vector3F center { 4.0f, -2.0f, 1.0f };
		const utility::math::Vector3F halfExtents { 1.0f, 2.0f, 3.0f };

		const auto transform = evan::boxTransform(center, halfExtents);

		ASSERT_TRUE(transform.has_value());

		const glm::vec3 corner = apply(*transform, { 0.5f, 0.5f, 0.5f });

		EXPECT_NEAR(corner.x, 5.0f, kEpsilon);
		EXPECT_NEAR(corner.y, 0.0f, kEpsilon);
		EXPECT_NEAR(corner.z, 4.0f, kEpsilon);
	}

	TEST(DebugGeometry, BoxTransformRejectsDegenerateExtents)
	{
		const utility::math::Vector3F center { 0.0f, 0.0f, 0.0f };

		EXPECT_FALSE(
			evan::boxTransform(center, { 0.0f, 1.0f, 1.0f }).has_value());
		EXPECT_FALSE(
			evan::boxTransform(center, { 1.0f, -1.0f, 1.0f }).has_value());
	}

	TEST(DebugGeometry, MeshesWithTheSameShapeAndColourAreEqual)
	{
		const utility::graphic::Color32Bit color(10, 20, 30, 255);

		EXPECT_EQ(evan::makeUnitRayMesh(color), evan::makeUnitRayMesh(color));
		EXPECT_EQ(evan::makeUnitBoxMesh(color), evan::makeUnitBoxMesh(color));
		EXPECT_NE(evan::makeUnitRayMesh(color),
				  evan::makeUnitRayMesh(
					  utility::graphic::Color32Bit(10, 20, 31, 255)));
	}
}	 // namespace xider::tests
