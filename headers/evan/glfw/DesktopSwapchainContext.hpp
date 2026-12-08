/*
** ETIB PROJECT, 2026
** evan
** File description:
** DesktopSwapchainContext
*/

#pragma once

#include "evan/WindowSwapchainContext.hpp"

namespace evan
{
	/**
	 * @brief Compatibility alias for the GLFW swapchain context.
	 *
	 * The implementation is shared with every window surface backend; see
	 * WindowSwapchainContext.
	 */
	using DesktopSwapchainContext = WindowSwapchainContext;
}	 // namespace evan
