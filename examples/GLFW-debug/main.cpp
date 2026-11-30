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

#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

#include <utility/graphic/color.hpp>
#include <utility/graphic/mesh.hpp>
#include <utility/graphic/position.hpp>
#include <utility/graphic/primitive.hpp>
#include <utility/graphic/ray.hpp>
#include <utility/math/vector.hpp>
#include <utility/event/keyboard_event.hpp>
#include <utility/system_io/default_system_io.hpp>
#include <utility/ressource_provider.hpp>

#if defined(__APPLE__)
	#include <evan/glfw/platform/MacOsDesktopPlatform.hpp>
#elif defined(__linux__)
	#include <evan/glfw/platform/LinuxDesktopPlatform.hpp>
#elif defined(_WIN32)
	#include <evan/glfw/platform/WindowsPlatform.hpp>
#else
	#error "GLFW-debug has no desktop platform for this operating system"
#endif

#include <evan/DebugRenderer.hpp>
#include <evan/Engine.hpp>

namespace
{
	/**
	 * @brief Builds an axis-aligned cube centred on @p center.
	 *
	 * The position is baked into the vertices because `Engine::createObject`
	 * does not apply a pose to a `Primitive`; the debug box around it is
	 * placed by a transform instead.
	 */
	utility::graphic::Mesh
		buildCubeMesh(const utility::graphic::PositionF &center, float half,
					  const utility::graphic::Color32Bit &color)
	{
		utility::graphic::Mesh mesh({}, {});

		const auto addVertex = [&mesh, &center, &color](float x, float y,
														float z) {
			utility::graphic::VertexF vertex;

			vertex.setPosition(utility::graphic::PositionF(
				center.getX() + x, center.getY() + y, center.getZ() + z));
			vertex.setColor(color);
			mesh.addVertex(vertex);
		};

		addVertex(-half, -half, -half);	   // 0
		addVertex(half, -half, -half);	   // 1
		addVertex(half, half, -half);	   // 2
		addVertex(-half, half, -half);	   // 3
		addVertex(-half, -half, half);	   // 4
		addVertex(half, -half, half);	   // 5
		addVertex(half, half, half);	   // 6
		addVertex(-half, half, half);	   // 7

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

	/**
	 * @brief Ray from the cube centre towards the camera.
	 */
	utility::graphic::RayF
		buildDebugRay(const utility::graphic::PositionF &center)
	{
		utility::graphic::RayF ray;

		ray.setOrigin(center);
		ray.setDirection(utility::math::Vector3F { 0.0f, 0.0f, 1.0f });

		return ray;
	}
}	 // namespace

int main(void)
{
#if defined(__APPLE__)
	auto platform = std::make_shared<evan::MacOsDesktopPlatform>(
		"evan debug renderer", 800, 600);
#elif defined(__linux__)
	auto platform = std::make_shared<evan::LinuxDesktopPlatform>(
		"evan debug renderer", 800, 600);
#else
	auto platform = std::make_shared<evan::WindowsDesktopPlatform>(
		"evan debug renderer", 800, 600);
#endif

	auto systemIO = std::make_shared<utility::DefaultSystemIO>();
	auto ressourceProvider =
		std::make_shared<utility::RessourceProvider>(*systemIO);

	evan::Engine engine(ressourceProvider, platform);

	// Reference content: the debug box and axis lines are placed around it.
	const utility::graphic::PositionF cubeCenter(0.0f, 0.0f, -3.0f);
	auto cube = std::make_shared<utility::graphic::Primitive>(
		std::vector<utility::graphic::Mesh> {
			buildCubeMesh(cubeCenter, 0.5f,
						  utility::graphic::Color32Bit(255, 255, 255, 255)) });
	engine.createObject(cube);

	evan::DebugRenderer debug(engine);

	// Persistent primitives: unit geometry created once and placed by a model
	// matrix. They survive a disable/enable cycle, so they are issued once.
	debug.drawBox(utility::math::Vector3F { cubeCenter.getX(),
											cubeCenter.getY(),
											cubeCenter.getZ() },
				  utility::math::Vector3F { 0.65f, 0.65f, 0.65f },
				  utility::graphic::Color32Bit(255, 165, 0, 255));

	evan::DebugRenderer::Style axisStyle;
	axisStyle.radius = 0.01f;

	const utility::math::Vector3F origin { cubeCenter.getX(), cubeCenter.getY(),
										   cubeCenter.getZ() };

	axisStyle.color = utility::graphic::Color32Bit(255, 64, 64, 255);
	debug.drawLine(
		origin, utility::math::Vector3F { origin.x + 1.0f, origin.y, origin.z },
		axisStyle);

	axisStyle.color = utility::graphic::Color32Bit(64, 255, 64, 255);
	debug.drawLine(
		origin, utility::math::Vector3F { origin.x, origin.y + 1.0f, origin.z },
		axisStyle);

	axisStyle.color = utility::graphic::Color32Bit(64, 128, 255, 255);
	debug.drawLine(
		origin, utility::math::Vector3F { origin.x, origin.y, origin.z + 1.0f },
		axisStyle);

	evan::DebugRenderer::Style rayStyle;
	rayStyle.color	= utility::graphic::Color32Bit(255, 255, 0, 255);
	rayStyle.radius = 0.015f;
	rayStyle.length = 2.0f;

	debug.drawRay(buildDebugRay(cubeCenter), rayStyle);

	engine.setEventCallback([&debug](
								std::shared_ptr<utility::event::Event> &event) {
		// Cursor and hand rays, automatically.
		debug.onEvent(event);

		const auto keyEvent =
			std::dynamic_pointer_cast<utility::event::KeyboardEvent>(event);

		if (keyEvent && keyEvent->getIsDownEvent()
			&& keyEvent->getKeycode()
				== utility::event::KeyboardEvent::KeyCode::Space) {
			debug.setEnabled(!debug.isEnabled());
			std::cout << "debug renderer "
					  << (debug.isEnabled() ? "enabled" : "disabled") << '\n';
		}
	});

	std::cout
		<< "Move the mouse to draw the cursor ray; press Space to toggle the "
		   "debug renderer.\n";

	while (!platform->shouldClose()) {
		engine.update();
		// Retarget the cursor ray with the view this frame will use.
		debug.beginFrame(engine.getView());
		engine.render();
		engine.pollEvents();
		debug.endFrame();
	}

	return 0;
}
