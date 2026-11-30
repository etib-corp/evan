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

#include <evan/glfw/platform/WindowsPlatform.hpp>

#ifdef EVAN_HAS_DEBUG_RENDERER
	#include <evan/DebugRenderer.hpp>
#endif
#include <evan/Engine.hpp>

int main(void)
{
	auto platform = std::make_shared<evan::WindowsDesktopPlatform>(
		"windows base", 800, 600);

	auto systemIO = std::make_shared<utility::DefaultSystemIO>();
	auto ressourceProvider =
		std::make_shared<utility::RessourceProvider>(*systemIO);

	evan::Engine engine(ressourceProvider, platform);

#ifdef EVAN_HAS_DEBUG_RENDERER
	evan::DebugRenderer debugRenderer(engine);

	engine.setEventCallback(
		[&debugRenderer](std::shared_ptr<utility::event::Event> &event) {
			debugRenderer.onEvent(event);
		});
#endif

	while (!platform->shouldClose()) {
		engine.update();
#ifdef EVAN_HAS_DEBUG_RENDERER
		debugRenderer.beginFrame(engine.getView());
#endif
		engine.render();
		engine.pollEvents();
#ifdef EVAN_HAS_DEBUG_RENDERER
		debugRenderer.endFrame();
#endif
	}
	return 0;
}
