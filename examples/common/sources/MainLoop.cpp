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

#include "evan_examples/Platform.hpp"

#ifdef EVAN_HAS_DEBUG_RENDERER
	#include <memory>

	#include <utility/event/event.hpp>

	#include <evan/DebugRenderer.hpp>
#endif

namespace evan::examples
{
	void runMainLoop(evan::Engine &engine, evan::IPlatform &platform,
					 std::size_t maxFrames)
	{
		std::size_t frame = 0;

		// The debug renderer lives outside the engine: it needs the events the
		// loop already polls and the view of the frame being drawn.
#ifdef EVAN_HAS_DEBUG_RENDERER
		evan::DebugRenderer debugRenderer(engine);

		engine.setEventCallback(
			[&debugRenderer](std::shared_ptr<utility::event::Event> &event) {
				debugRenderer.onEvent(event);
			});
#endif

		while (!platform.shouldClose()) {
			engine.update();
#ifdef EVAN_HAS_DEBUG_RENDERER
			debugRenderer.beginFrame(engine.getView());
#endif
			engine.render();
			engine.pollEvents();
#ifdef EVAN_HAS_DEBUG_RENDERER
			debugRenderer.endFrame();
#endif

			++frame;
			if (maxFrames != 0 && frame >= maxFrames) {
				break;
			}
		}
	}
}	 // namespace evan::examples
