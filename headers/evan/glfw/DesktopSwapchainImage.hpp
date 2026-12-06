/*
** ETIB PROJECT, 2026
** evan
** File description:
** DesktopSwapchainImage
*/

#pragma once

#include "evan/WindowSwapchainImage.hpp"

namespace evan
{
	/**
	 * @brief Compatibility alias for the GLFW swapchain image.
	 *
	 * The implementation is shared with every window surface backend; see
	 * WindowSwapchainImage.
	 */
	using DesktopSwapchainImage = WindowSwapchainImage;
}	 // namespace evan
