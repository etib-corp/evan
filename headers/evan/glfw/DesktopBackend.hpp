/*
** ETIB PROJECT, 2026
** evan
** File description:
** DesktopBackend
*/

#pragma once

#include "evan/WindowSurfaceBackend.hpp"

namespace evan
{
	class IDesktopPlatform;

	/**
	 * @brief GLFW desktop backend.
	 *
	 * Adds GLFW input callbacks on top of the shared window surface backend.
	 * The Vulkan instance, device, surface and swapchain support are owned by
	 * WindowSurfaceBackend.
	 */
	class DesktopBackend: public WindowSurfaceBackend
	{
		public:
		/**
		 * @brief Constructor for DesktopBackend.
		 *
		 * @param platform The desktop platform providing the GLFW window.
		 *
		 * @throws std::logic_error When @p platform is not an
		 * IDesktopPlatform.
		 */
		DesktopBackend(const IPlatform &platform);

		/**
		 * @brief Destructor for DesktopBackend.
		 */
		~DesktopBackend() override = default;

		private:
		/**
		 * @brief Register the GLFW input callbacks that feed platform events.
		 *
		 * @param platform The desktop platform owning the window.
		 */
		void setupCallbackEvent(const IDesktopPlatform &platform);
	};
}	 // namespace evan
