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

/**
 * @file main.cpp
 * @brief Minimal desktop example: one lit cube in front of the camera.
 *
 * This is the smallest complete Evan application: it creates the platform,
 * builds a mesh, hands it to the engine and runs the update/render/poll loop.
 * The same source builds on Linux, macOS and Windows; the platform class is
 * selected by `examples/common`.
 */

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include <evan_examples/Platform.hpp>

#include <evan/Engine.hpp>

#include <utility/graphic/color.hpp>
#include <utility/graphic/mesh.hpp>
#include <utility/graphic/primitive.hpp>
#include <utility/graphic/vertex.hpp>

namespace
{
	/**
	 * @brief Builds a plain white cube centered on the origin.
	 *
	 * The geometry stays in local space: the engine places it with the
	 * per-object transform uploaded by Engine::setObjectTransform.
	 *
	 * @return A unit cube with 8 vertices and 36 indices.
	 */
	utility::graphic::Mesh buildUnitCubeMesh(void)
	{
		constexpr float half = 0.5f;
		const utility::graphic::Color32Bit white(255, 255, 255, 255);

		utility::graphic::Mesh mesh(std::vector<utility::graphic::VertexF> {},
									std::vector<uint32_t> {});

		const auto addVertex = [&](float x, float y, float z) {
			utility::graphic::VertexF vertex;
			vertex.setPosition(utility::graphic::PositionF(x, y, z));
			vertex.setColor(white);
			mesh.addVertex(vertex);
		};

		// 8 corners of an axis-aligned cube.
		addVertex(-half, -half, -half);	   // 0
		addVertex(half, -half, -half);	   // 1
		addVertex(half, half, -half);	   // 2
		addVertex(-half, half, -half);	   // 3
		addVertex(-half, -half, half);	   // 4
		addVertex(half, -half, half);	   // 5
		addVertex(half, half, half);	   // 6
		addVertex(-half, half, half);	   // 7

		// 12 triangles (36 indices), CCW as seen from outside.
		for (const uint32_t index:
			 { 0u, 3u, 2u, 0u, 2u, 1u,		  // back   (-Z)
			   4u, 5u, 6u, 4u, 6u, 7u,		  // front  (+Z)
			   0u, 1u, 5u, 0u, 5u, 4u,		  // bottom (-Y)
			   3u, 7u, 6u, 3u, 6u, 2u,		  // top    (+Y)
			   0u, 4u, 7u, 0u, 7u, 3u,		  // left   (-X)
			   1u, 2u, 6u, 1u, 6u, 5u }) {	  // right  (+X)
			mesh.addIndex(index);
		}

		return mesh;
	}
}	 // namespace

int main(void)
{
	auto platform  = evan::examples::createPlatform({ "evan base", 800, 600 });
	auto resources = evan::examples::createResources(*platform);

	evan::Engine engine(resources.ressourceProvider, platform);

	auto cube = std::make_shared<utility::graphic::Primitive>(
		std::vector<utility::graphic::Mesh> { buildUnitCubeMesh() });
	const std::size_t objectID = engine.createObject(cube);

	// The camera sits at the origin and looks down -Z.
	engine.setObjectTransform(
		objectID,
		glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -2.5f)));

	evan::examples::runMainLoop(engine, *platform);
	return 0;
}
