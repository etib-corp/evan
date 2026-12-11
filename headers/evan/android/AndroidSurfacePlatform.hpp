/*
** ETIB PROJECT, 2026
** evan
** File description:
** AndroidSurfacePlatform
*/

#pragma once

#include "evan/IWindowSurfacePlatform.hpp"

#include <filesystem>

#if defined(__ANDROID__)
	#include <android/native_window.h>
#else
struct ANativeWindow;
#endif

namespace evan
{
	/**
	 * @brief Android window surface platform.
	 *
	 * Presents through a native `ANativeWindow` (for example the window handed
	 * to a `NativeActivity` by `APP_CMD_INIT_WINDOW`) instead of an OpenXR
	 * session. The platform does not own the window and never destroys it: the
	 * application keeps the window alive for as long as the platform and the
	 * engine built from it are used.
	 *
	 * The platform does not pump the Android input queue. Applications keep
	 * polling their `ALooper` themselves and forward only lifecycle changes:
	 * a new window through setNativeWindow(), and shutdown through
	 * requestClose(). The swapchain detects window size changes through
	 * getFramebufferExtent() and recreates itself.
	 *
	 * Use AndroidNativePlatform instead when `android_native_app_glue` already
	 * drives the application and the lifecycle commands should be applied by
	 * the platform.
	 */
	class AndroidSurfacePlatform: public IWindowSurfacePlatform
	{
		public:
		/**
		 * @brief Constructs the platform around an existing native window.
		 *
		 * @param window The native window used for presentation. It may be
		 * null when the window is not ready yet; setNativeWindow() can provide
		 * it later, before the engine is created.
		 * @param cacheRoot Writable directory used for the Vulkan pipeline
		 * cache. An empty path disables persistence.
		 */
		explicit AndroidSurfacePlatform(ANativeWindow *window,
										std::filesystem::path cacheRoot = {});

		/**
		 * @brief Destructor for AndroidSurfacePlatform.
		 *
		 * The native window is owned by the application and is not released.
		 */
		~AndroidSurfacePlatform() override = default;

		/**
		 * @brief Replaces the native window used for presentation.
		 *
		 * Must be called before the Vulkan surface is created, i.e. before the
		 * engine is constructed. A window that changes after that point
		 * requires a new platform, backend and engine.
		 *
		 * @param window The new native window, or null when it is going away.
		 */
		void setNativeWindow(ANativeWindow *window);

		/**
		 * @brief Requests the engine loop to stop.
		 */
		void requestClose();

		/**
		 * @brief Get the instance extensions required by the Android surface.
		 *
		 * @return `VK_KHR_surface` and `VK_KHR_android_surface`, plus
		 * `VK_EXT_debug_utils` when validation layers are enabled.
		 */
		std::vector<std::string> getRequiredInstanceExtensions() const override;

		/**
		 * @brief Check whether requestClose() was called.
		 *
		 * @return True when the loop should stop.
		 */
		bool shouldClose() const override;

		/**
		 * @brief Poll events for the Android surface platform.
		 *
		 * Android input is delivered to the application's own looper, so this
		 * method only clears the sticky error and returns no events.
		 *
		 * @param deviceBackend Unused.
		 * @return An empty event list.
		 */
		std::vector<std::shared_ptr<utility::event::Event>>
			pollEvents(ADeviceBackend &deviceBackend) override;

		/**
		 * @brief Create the Vulkan backend presenting to the native window.
		 *
		 * @return The created window surface backend.
		 */
		std::shared_ptr<ADeviceBackend> createDeviceBackend() const override;

		/**
		 * @brief Create the swapchain context for the native window.
		 *
		 * @param deviceContext The device context of the created backend.
		 * @return The created swapchain context with a default camera view.
		 */
		std::shared_ptr<ASwapchainContext> createSwapchainContext(
			const DeviceContext &deviceContext) const override;

		/**
		 * @brief Create the `VK_KHR_android_surface` surface.
		 *
		 * @param instance The Vulkan instance that owns the surface.
		 * @return The created surface.
		 *
		 * @throws std::runtime_error When no window is set or Vulkan rejects
		 * the surface.
		 */
		VkSurfaceKHR createSurface(VkInstance instance) const override;

		/**
		 * @brief Get the current native window size in pixels.
		 *
		 * @return The window extent, or `{0, 0}` when no window is set.
		 */
		VkExtent2D getFramebufferExtent() const override;

		/**
		 * @brief Get the application cache directory.
		 *
		 * Android applications can only write inside the directories the
		 * system gives them, so the directory is supplied by the application
		 * through the constructor. Applications use it as the writable root of
		 * the `SystemIO` they hand to the engine.
		 *
		 * @return The configured cache root, or an empty path when it was not
		 * supplied.
		 */
		[[nodiscard]] std::filesystem::path getCacheRoot() const override;

		private:
		/**
		 * @brief Non-owning native window used for presentation.
		 */
		ANativeWindow *_window = nullptr;

		/**
		 * @brief Writable root for the pipeline cache blob.
		 */
		std::filesystem::path _cacheRoot;

		/**
		 * @brief Set by requestClose(); read by shouldClose().
		 */
		bool _shouldClose = false;
	};
}	 // namespace evan
