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

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "evan/Engine.hpp"
#include "evan/IPlatform.hpp"

#include <utility/ressource_provider.hpp>
#include <utility/system_io/default_system_io.hpp>

namespace evan::examples
{
	/**
	 * @brief Window requested from the platform.
	 *
	 * XR platforms own their display and ignore these values; only desktop
	 * platforms create a window from them.
	 */
	struct PlatformOptions {
		std::string title	 = "evan example";
		std::uint32_t width	 = 800;
		std::uint32_t height = 600;
	};

	/**
	 * @brief IO and resource provider shared by every example.
	 *
	 * The provider holds a reference to the system IO, so both members must
	 * outlive the engine.
	 */
	struct Resources {
		std::shared_ptr<utility::DefaultSystemIO> systemIO;
		std::shared_ptr<utility::RessourceProvider> ressourceProvider;
	};

	/**
	 * @brief Creates the system IO and the resource provider of an example.
	 *
	 * The platform cache root is handed to the IO as its writable root, so the
	 * engine persists the pipeline cache under the directory the platform
	 * allows the application to write to.
	 *
	 * @param platform Platform whose cache root the IO may write to.
	 * @return Both objects, ready to construct an Engine with.
	 */
	Resources createResources(const evan::IPlatform &platform);

	/**
	 * @brief Creates the platform of the current build.
	 *
	 * The implementation is selected once, in CMake, from the platform and
	 * backend options (GLFW desktop, or OpenXR on Linux), so examples never
	 * branch on the operating system.
	 *
	 * @param options Window title and size; ignored by XR platforms.
	 * @return The platform, owned by a shared pointer because the Engine
	 * shares it.
	 */
	std::shared_ptr<evan::IPlatform>
		createPlatform(const PlatformOptions &options);

	/**
	 * @brief Runs the canonical update/render/poll loop.
	 *
	 * When the build includes the optional debug renderer
	 * (`EVAN_HAS_DEBUG_RENDERER`), the loop owns one and drives it: every
	 * polled event is forwarded to it and each frame is wrapped between
	 * `beginFrame()` and `endFrame()`. An example that needs a handle on the
	 * renderer — the `debug` walkthrough, which toggles it at runtime, or the
	 * stress harness, which must keep debug draws out of its measurements —
	 * runs its own loop instead.
	 *
	 * @param engine Engine to drive.
	 * @param platform Platform that reports whether the window is still open.
	 * @param maxFrames Frames to run before returning; 0 runs until the
	 * platform asks to close.
	 */
	void runMainLoop(evan::Engine &engine, evan::IPlatform &platform,
					 std::size_t maxFrames = 0);
}	 // namespace evan::examples
