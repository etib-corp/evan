/*
** ETIB PROJECT, 2026
** evan
** File description:
** WindowSwapchainContext
*/

#pragma once

#include "evan/ASwapchainContext.hpp"

#include "evan/IWindowSurfacePlatform.hpp"
#include "evan/WindowSwapchainImage.hpp"

#include <memory>

namespace evan
{
	class DeviceContext;

	/**
	 * @brief Swapchain context for window surfaces.
	 *
	 * This class manages the swapchain for windowed applications, providing
	 * functionality to acquire images, get projection and view matrices, and
	 * handle synchronization. It inherits from ASwapchainContext and implements
	 * the necessary virtual functions for window surface behavior.
	 *
	 * The constructor initializes the swapchain context with the given device
	 * context and window surface platform. The destructor ensures proper
	 * cleanup of resources. The aquireImage function allows acquiring an image
	 * from the swapchain, while getProjection and getView provide the necessary
	 * matrices for rendering.
	 *
	 * @note This class is designed to work with Vulkan and a window surface
	 * platform, and it assumes that the necessary Vulkan setup has been
	 * performed before its instantiation. It also relies on the DeviceContext
	 * for managing Vulkan resources and synchronization.
	 */
	class WindowSwapchainContext: public ASwapchainContext
	{
		public:
		/**
		 * @brief Constructs a WindowSwapchainContext instance with the
		 * provided device context and window surface platform.
		 *
		 * This constructor initializes the swapchain context from the platform
		 * that owns the native window. It takes a reference to a DeviceContext
		 * instance, which provides access to Vulkan resources and
		 * synchronization mechanisms, and a reference to the platform, which
		 * provides the framebuffer extent used by the swapchain.
		 *
		 * @param deviceContext A reference to the DeviceContext instance that
		 * provides access to Vulkan resources and synchronization mechanisms.
		 * @param platform The window surface platform that owns the native
		 * window and outlives this context.
		 *
		 * @note The constructor performs necessary initialization steps to set
		 * up the swapchain context, including creating the swapchain,
		 * configuring synchronization primitives, and preparing for rendering
		 * operations. It is essential to ensure that the Vulkan instance and
		 * logical device have been properly initialized before creating an
		 * instance of WindowSwapchainContext.
		 */
		WindowSwapchainContext(const DeviceContext &deviceContext,
							   const IWindowSurfacePlatform &platform);

		~WindowSwapchainContext() override;

		/**
		 * @brief Destroys the swapchain and releases associated resources.
		 *
		 * This function overrides the pure virtual function from
		 * ASwapchainContext to handle the destruction of the swapchain and the
		 * release of any resources associated with it. It takes a Vulkan device
		 * as a parameter, which is used to perform the necessary cleanup
		 * operations. Implement this function to ensure that all resources
		 * related to the swapchain are properly released when the swapchain is
		 * no longer needed.
		 *
		 * @param device The Vulkan device used to perform cleanup operations
		 * for the swapchain.
		 *
		 * @note This function is essential for managing the lifecycle of the
		 * swapchain and ensuring that resources are properly released to
		 * prevent memory leaks and other issues in the rendering system. It
		 * should be implemented to handle the specific cleanup logic for the
		 * swapchain in the context of window surface applications.
		 */
		void destroy(VkDevice device) override;

		/**
		 * @brief Recreates the swapchain and associated resources.
		 *
		 * This function is responsible for recreating the swapchain and any
		 * associated resources when the swapchain becomes out of date or needs
		 * to be recreated due to changes in the window size or other factors.
		 * It takes a reference to the DeviceContext instance, which provides
		 * access to Vulkan resources and synchronization mechanisms. Implement
		 * this function to ensure that the swapchain is properly recreated and
		 * that all necessary resources are reinitialized for rendering
		 * operations.
		 *
		 * @param deviceContext A reference to the DeviceContext instance that
		 * provides access to Vulkan resources and synchronization mechanisms.
		 * @param renderpass The Vulkan render pass that will be used with the
		 * swapchain images during rendering operations.
		 */
		void recreateSwapchain(const DeviceContext &deviceContext,
							   VkRenderPass renderpass) override;

		/**
		 * @brief Acquires the next available image from the swapchain for
		 * rendering.
		 *
		 * This function overrides the pure virtual function from
		 * ASwapchainContext to handle the acquisition of the next available
		 * image from the swapchain for rendering. It takes several parameters,
		 * including the index of the image to acquire, the Vulkan device, a
		 * semaphore to signal when the image is available, a fence to signal
		 * when the image is in flight, and a reference to store the index of
		 * the acquired image. Implement this function to ensure that the
		 * rendering system can acquire images from the swapchain for rendering
		 * operations.
		 *
		 * @param index The index of the image to acquire from the swapchain.
		 * @param device The Vulkan device used to perform the image
		 * acquisition.
		 * @param imageAvailableSemaphore A Vulkan semaphore that will be
		 * signaled when the image is available for rendering.
		 * @param inFlightFence A Vulkan fence that will be signaled when the
		 * image is in flight and ready for rendering operations.
		 * @param imageIndex A reference to a uint32_t variable where the index
		 * of the acquired image will be stored.
		 *
		 * @return VkResult The result of the image acquisition operation,
		 * indicating success or failure. Implement this function to return
		 * appropriate Vulkan result codes based on the outcome of the image
		 * acquisition process.
		 *
		 * @note This function is crucial for managing the rendering workflow,
		 * as it allows the application to acquire images from the swapchain for
		 * rendering operations. Proper implementation of this function ensures
		 * that synchronization is handled correctly and that the rendering
		 * system can efficiently acquire and use images from the swapchain.
		 */
		VkResult aquireImage(uint32_t index, VkDevice device,
							 VkSemaphore imageAvailableSemaphore,
							 VkFence inFlightFence,
							 uint32_t &imageIndex) override;

		/**
		 * @brief Waits for the specified image to be available for rendering.
		 *
		 * This function overrides the pure virtual function from
		 * ASwapchainContext to handle waiting for a specific image to be
		 * available for rendering. In the context of desktop applications using
		 * a window surface, this function may not require any specific
		 * implementation, as synchronization is typically handled through
		 * Vulkan semaphores and fences. However, it is essential to provide an
		 * implementation to satisfy the interface requirements of
		 * ASwapchainContext.
		 *
		 * @param index The index of the image to wait for.
		 *
		 * @note This function does not perform any specific operations in the
		 * context of window surface applications, as synchronization is
		 * managed through Vulkan primitives. However, it is implemented to
		 * fulfill the interface requirements of ASwapchainContext and to
		 * provide a placeholder for any potential future synchronization logic
		 * that may be needed for specific use cases or platform-specific
		 * behavior.
		 */
		void waitForImage(uint32_t index) override
		{
		}

		/**
		 * @brief Retrieves the set of views to render (mutable).
		 *
		 * @return A mutable reference to the ViewSet.
		 */
		ViewSet &getViewSet() override;

		/**
		 * @brief Retrieves the set of views to render (const).
		 *
		 * @return A const reference to the ViewSet.
		 */
		const ViewSet &getViewSet() const override;

		/**
		 * @brief Retrieves the MSAA sample count used by this swapchain
		 * context.
		 *
		 * @return The device-level MSAA sample count.
		 */
		VkSampleCountFlagBits getMsaaSamples() const override;

		/**
		 * @brief Window surface swapchains signal the image-available semaphore
		 * through vkAcquireNextImageKHR.
		 *
		 * @return True.
		 */
		bool usesImageAvailableSemaphore() const override;

		/**
		 * @brief Window surface swapchains must be recreated when the window
		 * framebuffer is resized.
		 *
		 * @return True when the current framebuffer extent differs from the
		 * extent the swapchain was built for. A zero-sized window does not
		 * request a recreation.
		 */
		bool needsSwapchainRecreation() const override;

		private:
		/**
		 * @brief The set of views rendered by this swapchain context.
		 */
		ViewSet _viewSet;

		/**
		 * @brief Platform that owns the native window and reports its extent.
		 */
		const IWindowSurfacePlatform *_platform = nullptr;

		/**
		 * @brief MSAA sample count used by this swapchain context.
		 */
		VkSampleCountFlagBits _msaaSamples = VK_SAMPLE_COUNT_1_BIT;

		/**
		 * @brief Framebuffer extent the current swapchain was built for.
		 */
		VkExtent2D _lastFramebufferExtent = { 0, 0 };
	};
}	 // namespace evan
