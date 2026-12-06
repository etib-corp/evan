/*
** ETIB PROJECT, 2026
** evan
** File description:
** DeviceContext
*/

#pragma once

#include "evan/EvanPlatform.hpp"
#include "evan/ADeviceBackend.hpp"
#include "evan/GeometryCache.hpp"
#include "evan/PipelineCache.hpp"
#include "evan/TransferManager.hpp"

#include "evan/IPlatform.hpp"

#include <utility/logging/loggable.hpp>
#include <utility/logging/default_logger.hpp>

#include <filesystem>
#include <iostream>
#include <memory>

namespace utility
{
	class SystemIO;
}	 // namespace utility

namespace evan
{
	/**
	 * @class DeviceContext
	 *
	 * @brief Represents the device context for the engine, managing
	 * Vulkan-related resources and operations.
	 *
	 * The DeviceContext class encapsulates the Vulkan instance, physical
	 * device, logical device, graphics queue, command pool, and MSAA samples.
	 * It provides a structured way to manage these resources and perform
	 * operations related to Vulkan rendering.
	 */
	class DeviceContext:
		protected utility::logging::Loggable<DeviceContext,
											 utility::logging::DefaultLogger>
	{
		public:
		/**
		 * @brief Constructs a DeviceContext instance using the provided
		 * platform.
		 *
		 * This constructor initializes the device context by creating a Vulkan
		 * instance, selecting a physical device, creating a logical device, and
		 * setting up the graphics queue and command pool. It also determines
		 * the maximum usable sample count for MSAA and sets up the Vulkan debug
		 * messenger for validation layers.
		 *
		 * @param platform A reference to an IPlatform instance that provides
		 * platform-specific implementations for Vulkan device management
		 * operations. The platform is used to create the Vulkan instance,
		 * select the physical device, and create the logical device.
		 * @param systemIO File system used to load and persist the pipeline
		 * cache. Must outlive the device context.
		 * @param pipelineCachePath Path of the persisted pipeline cache, or an
		 * empty path to keep the cache in memory only.
		 *
		 * @note The constructor performs several Vulkan initialization steps,
		 * including:
		 * - Creating a Vulkan instance using the platform's createInstance
		 * method.
		 * - Selecting a physical device using the platform's pickPhysicalDevice
		 * method.
		 * - Creating a logical device using the platform's createLogicalDevice
		 * method.
		 * - Creating a graphics queue and command pool for rendering
		 * operations.
		 * - Determining the maximum usable sample count for MSAA.
		 * - Setting up the Vulkan debug messenger for validation layers.
		 */
		DeviceContext(const IPlatform &platform, utility::SystemIO &systemIO,
					  std::filesystem::path pipelineCachePath);

		/**
		 * @brief Constructs a DeviceContext with an explicit pipeline cache
		 * path.
		 *
		 * Behaves like the platform-only constructor, but persists the
		 * pipeline cache to the given path instead of asking the platform for
		 * one. `Engine` passes the path resolved by
		 * `evan::resolvePipelineCachePath`, so the resource provider writable
		 * root is preferred over the platform cache root.
		 *
		 * @param platform A reference to an IPlatform instance that provides
		 * platform-specific implementations for Vulkan device management
		 * operations.
		 * @param pipelineCachePath Path of the persisted pipeline cache, or an
		 * empty path to keep the cache in memory only.
		 */
		DeviceContext(const IPlatform &platform,
					  const std::filesystem::path &pipelineCachePath);

		 * @brief Releases the device resources and persists the pipeline
		 * cache.
		 *
		 * The cache is flushed through the IO given to the constructor, which
		 * must therefore still be alive.
		 */
		~DeviceContext();

		/**
		 * @brief Retrieves the number of MSAA samples used by this device
		 * context.
		 *
		 * Defaults to VK_SAMPLE_COUNT_1_BIT, that is no multisampling.
		 *
		 * @return VkSampleCountFlagBits The MSAA sample count flag bits
		 * representing the number of samples per pixel for multisample
		 * anti-aliasing operations.
		 */
		VkSampleCountFlagBits getMsaaSamples() const;

		/**
		 * @brief Overrides the MSAA sample count used by this device context.
		 *
		 * Multisampling is disabled by default: every draw pays the multiplied
		 * color and depth bandwidth and the resolve pass, whether or not the
		 * scene benefits from it. Applications raise the count to 2x or 4x when
		 * the extra edge quality is worth that cost.
		 *
		 * The requested count is applied only when it is supported by both the
		 * framebuffer color and depth attachments of the physical device and
		 * stays within the supported cap (see getMaxSupportedMsaaSamples);
		 * otherwise the current value is kept and a warning is logged. The
		 * EVAN_MSAA environment variable takes precedence over @p samples, so
		 * the cost of multisampling can be measured without a rebuild.
		 *
		 * @param samples The MSAA sample count flag bits to use.
		 */
		void setMsaaSamples(VkSampleCountFlagBits samples);

		/**
		 * @brief Retrieves the highest MSAA sample count this device accepts.
		 *
		 * Derived from the sample counts supported by both the framebuffer
		 * color and depth attachments, capped at VK_SAMPLE_COUNT_4_BIT.
		 *
		 * @return The highest sample count an application may request.
		 */
		VkSampleCountFlagBits getMaxSupportedMsaaSamples() const;

		/**
		 * @brief Retrieves a shared pointer to the ADeviceBackend instance
		 * associated with this device context.
		 *
		 * @return std::shared_ptr<ADeviceBackend> A shared pointer to the
		 * ADeviceBackend instance, which provides platform-specific
		 * implementations for Vulkan device management operations. This allows
		 * access to methods for creating Vulkan instances, logical devices, and
		 * picking physical devices, enabling abstraction and flexibility in the
		 * device context implementation.
		 */
		std::shared_ptr<ADeviceBackend> getDeviceBackend() const;

		/**
		 * @brief Retrieves the Vulkan command pool associated with this device
		 * context.
		 *
		 * @return VkCommandPool The Vulkan command pool used to allocate
		 * command buffers for recording rendering commands. The command pool is
		 * created during the initialization of the device context and is
		 * configured to allow individual command buffers to be reset.
		 */
		VkCommandPool getCommandPool() const;

		/**
		 * @brief Retrieves the Vulkan graphics queue associated with this
		 * device context.
		 *
		 * @return VkQueue The Vulkan graphics queue used to submit rendering
		 * commands to the GPU. The graphics queue is created during the
		 * initialization of the device context and is obtained from the logical
		 * device based on the determined graphics queue family index.
		 */
		VkQueue getGraphicsQueue() const;

		/**
		 * @brief Retrieves the transfer manager used to upload resources
		 * asynchronously without draining the graphics queue.
		 *
		 * @return TransferManager& The transfer manager owned by this device
		 * context.
		 */
		TransferManager &getTransferManager();

		/**
		 * @brief Retrieves the pipeline cache used when creating pipelines.
		 *
		 * The returned cache is passed to `vkCreateGraphicsPipelines` so the
		 * driver can reuse pipelines it already compiled, either earlier in
		 * this run or during a previous one when the blob was reloaded from
		 * disk.
		 *
		 * @return A reference to the pipeline cache owned by this device
		 * context.
		 */
		const PipelineCache &getPipelineCache() const;

		/**
		 * @brief Retrieves the geometry cache of this device.
		 *
		 * The cache shares the `GPUMesh` of objects built from identical
		 * mesh content, so the same geometry is uploaded once instead of
		 * once per object. It is scoped to the device because the buffers it
		 * shares are allocated on that device.
		 *
		 * @return A reference to the geometry cache owned by this device
		 * context.
		 */
		GeometryCache &getGeometryCache();

		protected:
		/**
		 * The graphics queue, which is used to
		 * submit rendering commands to the GPU.
		 */
		VkQueue _graphicsQueue;

		/**
		 * The command pool, which is used to
		 * allocate command buffers for
		 * recording rendering commands.
		 */
		VkCommandPool _commandPool;

		/**
		 * Owns staging memory and command buffers for asynchronous uploads.
		 */
		TransferManager _transferManager;

		/**
		 * Pipeline cache shared by every pipeline created for this device.
		 *
		 * It is created with the device and persisted on destruction, so the
		 * pipelines compiled by a run are available to the next one.
		 */
		PipelineCache _pipelineCache;

		/**
		 * Geometry shared by the render objects built on this device.
		 *
		 * Objects built from identical mesh content get the same `GPUMesh`,
		 * so the vertex and index buffers are uploaded once and the renderer
		 * can merge their draws into a single instanced draw.
		 */
		GeometryCache _geometryCache;

		/**
		 * The number of samples used for multisampling
		 * anti-aliasing (MSAA), which is a technique used
		 * to improve the visual quality of rendered
		 * images by reducing aliasing artifacts.
		 *
		 * Defaults to a single sample, which disables MSAA.
		 */
		VkSampleCountFlagBits _msaaSamples = VK_SAMPLE_COUNT_1_BIT;

		/**
		 * A shared pointer to the ADeviceBackend instance,
		 * which provides platform-specific implementations
		 * for Vulkan device management operations.
		 * This allows the DeviceContext to utilize the backend's methods
		 */
		std::shared_ptr<ADeviceBackend> _deviceBackend;

		/**
		 * Vulkan debug messenger for validation layers.
		 * This member variable holds the handle to the Vulkan debug messenger,
		 * which is used to receive debug messages from the Vulkan validation
		 * layers. The debug messenger is set up during the initialization of
		 * the device context and is configured to capture messages of various
		 * severity levels and types, providing valuable information for
		 * debugging and development purposes.
		 *
		 * @note The debug messenger is created using the
		 * `vkCreateDebugUtilsMessengerEXT` function and requires the
		 * `VK_EXT_debug_utils` extension to be enabled in the Vulkan instance.
		 * Ensure that the extension is available and enabled for proper
		 * functionality of the debug messenger.
		 */
		VkDebugUtilsMessengerEXT _debugMessenger = VK_NULL_HANDLE;

		private:
		/**
		 * @brief Queries the sample counts supported by the physical device.
		 *
		 * Intersects the framebuffer color and depth sample counts, because a
		 * render pass needs both attachments to use the same count.
		 *
		 * @return The mask of sample counts usable for color and depth.
		 */
		VkSampleCountFlags getFramebufferSampleCounts() const;

		/**
		 * @brief Creates a Vulkan command pool for the device context.
		 *
		 * Initializes a command pool with the specified queue family index and
		 * flags. The command pool is configured to allow individual command
		 * buffers to be reset.
		 *
		 * @note The queue family index is currently hardcoded to 0, assuming
		 * the graphics queue family is at that index. This should be replaced
		 * with dynamic queue family selection in production code.
		 *
		 * @see vkCreateCommandPool
		 * @see VkCommandPoolCreateInfo
		 */
		void createCommandPool();

		/**
		 * @brief Creates the graphics queue for the device context.
		 *
		 * This function retrieves the graphics queue from the logical
		 * device and stores it in the _graphicsQueue member variable.
		 * It assumes that the logical device has already been created and
		 * that the graphics queue family index has been determined.
		 */
		void createGraphicsQueue();

		/**
		 * @brief Checks if the Vulkan debug utils extension is supported by the
		 * Vulkan instance.
		 *
		 * This function enumerates the available instance extensions and checks
		 * if the `VK_EXT_debug_utils` extension is available.
		 * @param instance The Vulkan instance to check for extension support.
		 * @return `true` if the extension is supported, `false` otherwise.
		 */
		bool checkDebugUtilsSupport(VkInstance instance);

		/**
		 * @brief Checks if the `VK_EXT_debug_utils` extension is enabled on
		 * the given Vulkan instance.
		 *
		 * This function verifies that the extension has actually been enabled
		 * when the instance was created. It does so by resolving the
		 * `vkCreateDebugUtilsMessengerEXT` entry point through
		 * `vkGetInstanceProcAddr`, which only returns a valid function pointer
		 * when the extension is enabled on the instance.
		 *
		 * @param instance The Vulkan instance to check.
		 * @return `true` if the extension is enabled, `false` otherwise.
		 */
		bool checkDebugUtilsEnabled(VkInstance instance);

		/**
		 * @brief Destroys a previously created Vulkan debug messenger.
		 *
		 * This function resolves the `vkDestroyDebugUtilsMessengerEXT` entry
		 * point and uses it to destroy the debug messenger associated with the
		 * given instance.
		 *
		 * @param instance The Vulkan instance the messenger was created from.
		 * @param debugMessenger The debug messenger handle to destroy.
		 */
		void destroyDebugUtilsMessengerEXT(
			VkInstance instance, VkDebugUtilsMessengerEXT debugMessenger);

		/**
		 * @brief Sets up the Vulkan debug messenger for the device context.
		 *
		 * This function initializes the Vulkan debug messenger, which is used
		 * to receive debug messages from the Vulkan validation layers. It
		 * configures the messenger to capture messages of various severity
		 * levels and types, and registers a callback function to handle the
		 * incoming messages.
		 */
		void setupDebugMessenger();

		/**
		 * @brief Populates a VkDebugUtilsMessengerCreateInfoEXT structure with
		 * the necessary information for creating a Vulkan debug messenger.
		 *
		 * @param createInfo Reference to a VkDebugUtilsMessengerCreateInfoEXT
		 * structure that will be populated with the debug messenger creation
		 * details.
		 * @param debugCallback A function pointer to the debug callback
		 * function that will handle debug messages from the Vulkan validation
		 * layers.
		 *
		 * The populated structure includes:
		 * - Message severity levels: Verbose, Warning, and Error.
		 * - Message types: General, Validation, and Performance.
		 * - The user-defined callback function for handling debug messages.
		 */
		void populateDebugMessengerCreateInfo(
			VkDebugUtilsMessengerCreateInfoEXT &createInfo,
			PFN_vkDebugUtilsMessengerCallbackEXT debugCallback);

		/**
		 * @brief Creates a debug messenger for Vulkan instance debugging.
		 *
		 * This function wraps the Vulkan function
		 * `vkCreateDebugUtilsMessengerEXT` to create a debug messenger for
		 * capturing debug messages from the Vulkan validation layers.
		 *
		 * @param instance The Vulkan instance to associate the debug messenger
		 * with.
		 * @param pCreateInfo A pointer to a
		 * `VkDebugUtilsMessengerCreateInfoEXT` structure specifying the details
		 * of the debug messenger to be created.
		 * @param pAllocator A pointer to a `VkAllocationCallbacks` structure
		 * for custom memory allocation callbacks, or `nullptr` to use the
		 * default allocator.
		 * @param pDebugMessenger A pointer to a `VkDebugUtilsMessengerEXT`
		 * handle where the created debug messenger will be stored.
		 * @return `VK_SUCCESS` if the debug messenger was successfully created,
		 * or `VK_ERROR_EXTENSION_NOT_PRESENT` if the
		 * `vkCreateDebugUtilsMessengerEXT` function is not available.
		 *
		 * @note This function requires the `VK_EXT_debug_utils` extension to be
		 * enabled. Ensure that the extension is available and enabled in the
		 * Vulkan instance.
		 */
		VkResult createDebugUtilsMessengerEXT(
			VkInstance instance,
			const VkDebugUtilsMessengerCreateInfoEXT *pCreateInfo,
			const VkAllocationCallbacks *pAllocator,
			VkDebugUtilsMessengerEXT *pDebugMessenger);
	};
}	 // namespace evan
