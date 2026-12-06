/*
** ETIB PROJECT, 2026
** evan
** File description:
** IWindowSurfacePlatform
*/

#pragma once

#include "evan/IPlatform.hpp"

namespace evan
{
	/**
	 * @brief Platform abstraction for backends that present through a window
	 * surface.
	 *
	 * Window backends (GLFW on desktop, native windows on Android) share the
	 * same Vulkan device and swapchain code and only differ in how the
	 * presentation surface is created and how large the window currently is.
	 * This interface exposes those two facts, so the shared backend and
	 * swapchain classes stay independent from the windowing library.
	 */
	class IWindowSurfacePlatform: public IPlatform
	{
		public:
		/**
		 * @brief Destructor for IWindowSurfacePlatform.
		 */
		~IWindowSurfacePlatform() override = default;

		/**
		 * @brief Create the Vulkan presentation surface for the platform.
		 *
		 * The surface is created from the platform's native window and must be
		 * destroyed by the caller with `vkDestroySurfaceKHR` on the same
		 * instance.
		 *
		 * @param instance The Vulkan instance that owns the surface.
		 * @return The created surface.
		 *
		 * @throws std::runtime_error When the native window is missing or the
		 * surface cannot be created.
		 */
		virtual VkSurfaceKHR createSurface(VkInstance instance) const = 0;

		/**
		 * @brief Get the current window framebuffer size in pixels.
		 *
		 * The swapchain is recreated when this size differs from the size it
		 * was built for. A size with a zero dimension (minimised or detached
		 * window) must not trigger a recreation.
		 *
		 * @return The framebuffer extent, or `{0, 0}` when there is no window.
		 */
		virtual VkExtent2D getFramebufferExtent() const = 0;
	};
}	 // namespace evan
