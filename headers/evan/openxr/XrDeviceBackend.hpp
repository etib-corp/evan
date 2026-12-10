/*
** ETIB PROJECT, 2026
** evan
** File description:
** XrBackend
*/

#pragma once

#include "evan/openxr/ARLifecycle.hpp"
#include "evan/openxr/IXrPlatform.hpp"
#include "evan/openxr/OpenXrOptions.hpp"
#include "evan/openxr/XrExtensions.hpp"
#include "evan/openxr/XrManageActions.hpp"
#include "evan/openxr/XrPassthrough.hpp"

#include "evan/ADeviceBackend.hpp"

#include <cstring>
#include <iostream>
#include <memory>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <span>
#include <string_view>
#include <vector>

#define LEFT_HAND_INDEX	 0
#define RIGHT_HAND_INDEX 1

namespace evan
{
	/**
	 * @brief The XrDeviceBackend class is responsible for managing the OpenXR
	 * device backend, including instance creation, session management, and
	 * frame processing.
	 *
	 * This class encapsulates the functionality required to interface with the
	 * OpenXR runtime, including creating an instance, picking a physical
	 * device, creating a logical device, and managing the rendering loop for XR
	 * applications. It also handles platform-specific configurations and
	 * extensions required for OpenXR on different platforms.
	 */
	class XrDeviceBackend: public ADeviceBackend
	{
		public:
		/**
		 * @brief Constructs an XrDeviceBackend instance with the specified
		 * platform.
		 *
		 * Initializes the OpenXR instance and retrieves the system ID for the
		 * XR device. It also sets up the necessary resources for managing the
		 * XR session and rendering loop.
		 *
		 * @param platform The platform interface providing required extensions
		 * and configurations for OpenXR instance creation.
		 */
		XrDeviceBackend(const IPlatform &platform);

		~XrDeviceBackend() override;

		/**
		 * @brief Prepares the current frame for rendering in an OpenXR session.
		 *
		 * This method performs frame synchronization and view localization for
		 * OpenXR rendering. It waits for the next frame, begins frame
		 * processing, and retrieves the current view configurations. If the
		 * runtime indicates rendering should be skipped, the frame is properly
		 * concluded without processing.
		 *
		 * @param[in,out] swapchainContext Reference to the swapchain context
		 * that will be populated with view information for rendering.
		 *
		 * @return evan::Error::Ok if rendering should proceed,
		 * evan::Error::NotReady if the session is not running or the runtime
		 * indicates rendering should be skipped, or a mapped error if an
		 * OpenXR call fails.
		 *
		 * @details
		 * The method performs the following operations:
		 * - Verifies the XR session is running
		 * - Waits for the next frame from the runtime
		 * - Begins frame processing
		 * - Stores the predicted display time for rendering
		 * - Checks if rendering is required for this frame
		 * - If rendering is skipped, ends the frame with empty layer data
		 * - Locates and stores the current view poses and positions
		 *
		 * @note The swapchainContext must be castable to
		 * evan::XrSwapchainContext.
		 * @note On early return (evan::Error::NotReady), the frame may still be
		 * submitted to the runtime with empty content if shouldRender is false.
		 *
		 * @see xrWaitFrame, xrBeginFrame, xrEndFrame, xrLocateViews
		 */
		Error preprocessFrame(ASwapchainContext &swapchainContext) override;

		/**
		 * @brief Processes a frame by releasing the OpenXR swapchain image.
		 *
		 * This function releases the swapchain image associated with the given
		 * presentation information back to the OpenXR runtime for reuse.
		 *
		 * @param presentInfo The Vulkan present information for the frame
		 * (currently unused).
		 * @param swapchainImage Reference to the swapchain image to be
		 * released. Must be castable to evan::XrSwapchainImage.
		 *
		 * @return evan::Error::Ok if the swapchain image was released
		 * successfully, or a mapped error otherwise.
		 *
		 * @see XrSwapchainImageReleaseInfo
		 * @see xrReleaseSwapchainImage
		 */
		Error processFrame(VkPresentInfoKHR presentInfo,
						   ASwapchainImage &swapchainImage) override;

		/**
		 * @brief Postprocesses a frame and submits it to the OpenXR compositor.
		 *
		 * This method updates the projection layer views for the given
		 * swapchain context, constructs a composition layer with the updated
		 * views, and submits the frame to the OpenXR runtime via xrEndFrame().
		 *
		 * @param swapchainContext Reference to the swapchain context to
		 * postprocess. Must be a valid evan::XrSwapchainContext instance.
		 *
		 * @return evan::Error::Ok if the frame was successfully submitted to
		 * the OpenXR runtime, or a mapped error if xrEndFrame() failed.
		 *
		 * @details
		 * - Updates projection layer views in the swapchain context
		 * - Constructs an XrCompositionLayerProjection with the updated views
		 * - Sets the frame end info with predicted display time and opaque
		 * blend mode
		 * - Submits the frame to the OpenXR session
		 * - Logs errors to stderr if frame submission fails
		 *
		 * @note The swapchain context is cast to evan::XrSwapchainContext
		 * during processing. Ensure the provided context is of the correct
		 * derived type.
		 */
		Error postprocessFrame(ASwapchainContext &swapchainContext) override;

		/**
		 * @brief Finds the queue family indices for graphics and presentation
		 * operations.
		 *
		 * This method queries the OpenXR runtime to determine the queue family
		 * indices that support graphics and presentation operations. It returns
		 * a QueueFamilyIndices structure containing the indices of the graphics
		 * and presentation queue families, if they are found. If the required
		 * queue families are not found, the corresponding optional values in
		 * the QueueFamilyIndices structure will be empty.
		 *
		 * @return QueueFamilyIndices A structure containing the indices of the
		 * graphics and presentation queue families, if available.
		 */
		QueueFamilyIndices findQueueFamilies() override;

		/**
		 * @brief Count the number of available swapchain formats for the Vulkan
		 * device.
		 *
		 * This method queries the OpenXR runtime to determine how many
		 * swapchain formats are supported by the physical device. The count of
		 * swapchain formats is essential for creating a swapchain that is
		 * compatible with the device's capabilities.
		 *
		 * @return uint32_t The number of available swapchain formats supported
		 * by the Vulkan device.
		 */
		uint32_t countSwapchainFormats() const override;

		/**
		 * @brief Enumerates the available swapchain formats for the Vulkan
		 * device.
		 *
		 * This method retrieves the list of supported swapchain formats from
		 * the OpenXR runtime. It takes the count of swapchain formats as a
		 * parameter and returns a vector of int64_t values representing the
		 * available formats. These formats are crucial for configuring the
		 * swapchain to ensure compatibility with the device's capabilities.
		 *
		 * @param swapchainFormatCount The number of swapchain formats to
		 * enumerate, typically obtained from countSwapchainFormats().
		 *
		 * @return std::vector<int64_t> A vector containing the enumerated
		 * swapchain formats supported by the Vulkan device.
		 */
		std::vector<int64_t> enumerateSwapchainFormats(
			uint32_t swapchainFormatCount) const override;

		/**
		 * @brief Enumerates the available view configurations for the OpenXR
		 * system.
		 *
		 * This method queries the OpenXR runtime to retrieve the list of
		 * supported view configurations for the XR system. It returns a vector
		 * of XrViewConfigurationView structures, each containing information
		 * about a specific view configuration, such as recommended image rect
		 * dimensions and swapchain sample counts. This information is essential
		 * for setting up the rendering pipeline to match the capabilities of
		 * the XR device.
		 *
		 * @return std::vector<XrViewConfigurationView> A vector containing the
		 * enumerated view configurations supported by the OpenXR system. Each
		 * entry in the vector provides details about a specific view
		 * configuration, which can be used to configure the rendering pipeline
		 * accordingly.
		 */
		std::vector<XrViewConfigurationView>
			enumerateViewConfigurations() const;

		/**
		 * @brief Polls input actions for the OpenXR session.
		 *
		 * This method is responsible for polling the input actions defined for
		 * the OpenXR session, including actions for the left and right hands.
		 * It interacts with the action manager to retrieve the current state of
		 * input actions and to handle any user interactions within the XR
		 * environment. Polling actions is essential for enabling responsive and
		 * interactive experiences in the XR application.
		 *
		 * @note The implementation of this method may involve querying the
		 * action manager for the state of various input actions and generating
		 * events based on the retrieved state, which can then be processed by
		 * the application to respond to user input in the XR environment.
		 *
		 * @return A vector of shared pointers to events representing the
		 * current state of all managed actions, which can be used by the
		 * application to respond to user input in the XR environment.
		 */
		std::vector<std::shared_ptr<utility::event::Event>> pollActions();

		/**
		 * @brief Retrieves the OpenXR session handle.
		 *
		 * @return XrSession The active OpenXR session, or XR_NULL_HANDLE if
		 * the session has not been created.
		 */
		XrSession getSession() const
		{
			return _session;
		}

		/**
		 * @brief Retrieves the primary view configuration type selected for
		 * this OpenXR system.
		 *
		 * The value is chosen during construction by enumerating the view
		 * configurations supported by the runtime and preferring stereo over
		 * mono.
		 *
		 * @return XrViewConfigurationType The selected view configuration type.
		 */
		XrViewConfigurationType getViewConfigurationType() const
		{
			return _viewConfigurationType;
		}

		/**
		 * @brief Retrieves the user-configurable OpenXR options.
		 *
		 * These are copied from the platform when the backend is constructed.
		 *
		 * @return A const reference to the OpenXR options used by this backend.
		 */
		const OpenXrOptions &getOpenXrOptions() const
		{
			return _openXrOptions;
		}

		/**
		 * @brief Enumerates the primary view configuration types supported by
		 * the OpenXR system.
		 *
		 * @return std::vector<XrViewConfigurationType> The supported primary
		 * view configuration types, or an empty vector on failure.
		 */
		std::vector<XrViewConfigurationType>
			enumerateViewConfigurationTypes() const;

		/**
		 * @brief Selects a primary view configuration type from the ones
		 * supported by the runtime.
		 *
		 * Prefers XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, then
		 * XR_VIEW_CONFIGURATION_TYPE_PRIMARY_MONO, then the first entry. If no
		 * configuration is provided, PRIMARY_MONO is returned as a safe
		 * fallback.
		 *
		 * @param configurations The view configuration types enumerated from
		 * the OpenXR system.
		 * @return XrViewConfigurationType The most appropriate configuration
		 * for a head-mounted display.
		 */
		static XrViewConfigurationType selectViewConfigurationType(
			const std::vector<XrViewConfigurationType> &configurations);

		/**
		 * The OpenXR instance, which represents the
		 * connection between the application and the
		 * OpenXR runtime. It is used to create and manage
		 * OpenXR resources and to query the capabilities
		 * of the OpenXR implementation.
		 */
		XrInstance _XrInstance = XR_NULL_HANDLE;

		/**
		 * The OpenXR system ID, which represents the
		 * specific XR system (e.g., VR headset) that
		 * the application is targeting. It is used to
		 * query the capabilities of the XR system and
		 * to create sessions for rendering.
		 */
		XrSystemId _systemId = XR_NULL_SYSTEM_ID;

		/**
		 * The OpenXR session, which represents an active
		 * connection to the XR system. It is used to manage
		 * the lifecycle of the XR experience and to submit
		 * rendering commands for display on the XR device.
		 */
		XrSession _session = XR_NULL_HANDLE;

		/**
		 * The OpenXR space, which defines a coordinate system
		 * for the application. It is used to track the
		 * position and orientation of the XR device and to
		 * render content in the correct location within the
		 * XR environment.
		 */
		XrSpace _space = XR_NULL_HANDLE;

		/**
		 * @brief The action manager for handling input actions in the OpenXR
		 * session.
		 *
		 * This member variable is responsible for managing the input actions
		 * defined for the OpenXR session, including actions for the left and
		 * right hands. It encapsulates the functionality required to create and
		 * manage action sets, as well as to handle input from various input
		 * sources such as controllers and hand tracking. The action manager is
		 * essential for enabling interactive experiences in the XR environment
		 * by allowing the application to respond to user input in a flexible
		 * and extensible manner.
		 */
		std::unique_ptr<XrManageActions> _actionManager;

		/**
		 * Flag to track if the session is currently running.
		 *
		 * This is used to determine if the application should continue running
		 * or if it should exit based on the session state changes received from
		 * the OpenXR runtime.
		 */
		bool _sessionRunning = false;

		/**
		 * The predicted display time for the next frame, used for
		 * synchronizing rendering with the XR device's display
		 * refresh cycle. It is updated each frame to ensure
		 * smooth and responsive rendering in the XR environment.
		 */
		XrTime _predictedDisplayTime = 0;

		/**
		 * The count of view configurations available for the XR system, which
		 * indicates how many different ways the application can render content
		 * based on the capabilities of the XR device. This count is used to
		 * manage rendering for multiple views, such as for stereo rendering in
		 * VR applications.
		 */
		const static size_t _handCount = 2;

		/**
		 * Subaction paths for hand input actions, used to differentiate
		 * between left and right hand actions in the OpenXR session. These
		 * paths are used when polling input actions to determine which hand is
		 * associated with a particular action state, allowing for accurate
		 * handling of user input from both hands in the XR environment.
		 */
		std::array<XrPath, _handCount> _handActionSubactionPath;

		/**
		 * @brief Whether an OpenXR instance extension is available.
		 *
		 * @param name The extension name, for example "XR_FB_passthrough".
		 * @return True when the runtime reported the extension.
		 */
		[[nodiscard]] bool
			isExtensionSupported(std::string_view name) const noexcept;

		/**
		 * @brief Whether the runtime provides a passthrough extension.
		 *
		 * Checks the Khronos and Meta families. AR-005 combines this with the
		 * environment blend-mode query to answer isARSupported().
		 *
		 * @return True when a passthrough extension is available.
		 */
		[[nodiscard]] bool hasPassthroughExtension() const noexcept;

		/**
		 * @brief The cached OpenXR instance extensions.
		 *
		 * @return The extensions reported by the runtime at startup.
		 */
		[[nodiscard]] const std::vector<XrExtensionInfo> &
			getAvailableExtensions() const noexcept;

		/**
		 * @brief The AR extension functions resolved for this instance.
		 *
		 * Missing extensions leave their pointers null; use the matching
		 * has*() helper before calling.
		 *
		 * @return The loaded function table.
		 */
		[[nodiscard]] const XrInstanceFunctions &
			getInstanceFunctions() const noexcept;

		/**
		 * @brief The environment blend modes supported by the runtime.
		 *
		 * The list is enumerated once for the selected view configuration and
		 * keeps the runtime order.
		 *
		 * @return The supported blend modes.
		 */
		[[nodiscard]] const std::vector<XrEnvironmentBlendMode> &
			getSupportedEnvironmentBlendModes() const noexcept;

		/**
		 * @brief Whether the runtime supports an environment blend mode.
		 *
		 * @param mode The blend mode to look up.
		 * @return True when the mode was reported by the runtime.
		 */
		[[nodiscard]] bool supportsEnvironmentBlendMode(
			XrEnvironmentBlendMode mode) const noexcept;

		/**
		 * @brief Whether the runtime can do see-through AR.
		 *
		 * Requires a passthrough extension (AR-004) and alpha-blend or
		 * additive compositing (AR-005).
		 *
		 * @return True when the runtime meets both requirements.
		 */
		[[nodiscard]] bool isARCapable() const noexcept;

		/**
		 * @brief Whether this backend can currently start passthrough AR.
		 *
		 * Requires the passthrough extension, the loaded function pointers
		 * and the runtime passthrough capability.
		 *
		 * @return True when AR can be enabled.
		 */
		[[nodiscard]] bool isARSupported() const noexcept;

		/**
		 * @brief Whether passthrough AR is currently running.
		 *
		 * @return True after a successful setAREnabled(true).
		 */
		[[nodiscard]] bool isAREnabled() const noexcept;

		/**
		 * @brief Starts or stops passthrough AR.
		 *
		 * @param enabled True to start passthrough, false to stop it.
		 * @return Error::Ok, Error::Unsupported when AR is unavailable, or
		 * Error::NotReady when the session is not running.
		 */
		Error setAREnabled(bool enabled);

		/**
		 * @brief The passthrough subsystem owned by this backend.
		 *
		 * @return The subsystem, or nullptr when passthrough is unavailable.
		 */
		[[nodiscard]] XrPassthrough *getPassthrough() noexcept;

		/**
		 * @brief Sets the environment blend mode for the OpenXR system.
		 *
		 * @param mode The desired environment blend mode to set for the
		 * OpenXR system.
		 * @return Error::Ok when the mode is supported, Error::Unsupported
		 * otherwise.
		 */
		Error setEnvironmentBlendMode(XrEnvironmentBlendMode mode);

		/**
		 * @brief Retrieves the environment blend mode of the OpenXR system.
		 *
		 * The environment blend mode defines how the virtual content is blended
		 * with the real-world environment. This value is determined by querying
		 * the OpenXR runtime and is used to configure rendering and compositing
		 * behavior for the XR application.
		 *
		 * @return XrEnvironmentBlendMode The current environment blend mode of
		 * the OpenXR system.
		 */
		[[nodiscard]] XrEnvironmentBlendMode
			getEnvironmentBlendMode() const noexcept;

		/**
		 * @brief Chooses the default blend mode.
		 *
		 * Prefers opaque, which preserves the VR behavior, and falls back to
		 * the first supported mode for AR-only runtimes.
		 *
		 * @param supported The modes reported by the runtime.
		 * @return The mode to submit by default.
		 */
		[[nodiscard]] static XrEnvironmentBlendMode
			selectDefaultEnvironmentBlendMode(
				std::span<const XrEnvironmentBlendMode> supported) noexcept;

		/**
		 * @brief Applies the user's AR preference to the OpenXR session.
		 *
		 * This method checks the user's preference for augmented reality (AR)
		 * and applies it to the OpenXR session. It may involve enabling or
		 * disabling AR-related features, such as passthrough or environment
		 * blend modes, based on the user's configuration. The method ensures
		 * that the OpenXR session is configured according to the user's desired
		 * AR experience.
		 *
		 * @return evan::Error::Ok if the preference was applied successfully,
		 * or an appropriate error code if the operation failed.
		 */
		Error applyARPreference();

		/**
		 * @brief Records a session running-state change and applies AR.
		 *
		 * Centralises the write of the session flag and the AR preference
		 * application so READY and STOPPING cannot get the order wrong
		 *
		 * @param running True once xrBeginSession() succeeded, false once
		 * xrEndSession() returned.
		 */
		void onSessionRunning(bool running);

		protected:
		/**
		 * @brief Creates an OpenXR instance with the specified application name
		 * and version.
		 *
		 * This method initializes the OpenXR instance by configuring the
		 * necessary parameters, including the application name and version. It
		 * also retrieves the required instance extensions from the platform and
		 * includes them in the instance creation process. The created instance
		 * is stored in the member variable _XrInstance for later use in
		 * managing the XR session and rendering.
		 *
		 * @param platform The platform interface providing required extensions
		 * and configurations for OpenXR instance creation.
		 * @param appName The name of the application, used for identifying the
		 * application to the OpenXR runtime.
		 * @param appVersion The version of the application, used for
		 * identifying the application to the
		 */
		void createInstance(const IPlatform &platform,
							const std::string &appName,
							Version &appVersion) override;

		/**
		 * @brief Creates a logical device for the OpenXR session.
		 *
		 * This method sets up the necessary resources and configurations to
		 * create a logical device that can be used for rendering and
		 * interacting with the OpenXR session. It involves selecting
		 * appropriate queue families, configuring device features, and creating
		 * the logical device using the OpenXR runtime. The created logical
		 * device is essential for submitting rendering commands and managing
		 * resources within the XR environment.
		 *
		 * @note The implementation of this method may involve platform-specific
		 * configurations and may require additional parameters depending on the
		 * requirements of the OpenXR runtime and the capabilities of the
		 * underlying hardware.
		 */
		void createLogicalDevice() override;

		/**
		 * @brief Picks a physical device that is compatible with the OpenXR
		 * session.
		 *
		 * This method queries the OpenXR runtime to identify and select a
		 * physical device (e.g., GPU) that is compatible with the requirements
		 * of the XR session. It evaluates the available devices based on their
		 * capabilities, such as support for required features and extensions,
		 * and selects the most suitable device for rendering and interaction
		 * within the XR environment. The selected physical device is essential
		 * for creating a logical device and managing resources for the XR
		 * session.
		 *
		 * @note The implementation of this method may involve platform-specific
		 * considerations and may require additional parameters to evaluate the
		 * capabilities of the available devices effectively.
		 */
		void pickPhysicalDevice() override;

		/**
		 * @brief Creates a visualized space for the XR session.
		 *
		 * This method sets up a reference space that can be used for rendering
		 * and tracking within the XR environment. It defines the coordinate
		 * system for the application and allows for accurate tracking of the XR
		 * device's position and orientation in the virtual space.
		 *
		 * @note This function should be called after creating the OpenXR
		 * session and before starting the rendering loop to ensure that the
		 * application has a valid space for rendering and tracking.
		 */
		void createVisualizedSpace();

		/**
		 * Retrieves the list of Vulkan instance extensions available for the
		 * validation layer.
		 *
		 * This function enumerates all instance extension properties supported
		 * by the VK_LAYER_KHRONOS_validation layer. It performs two queries:
		 * first to determine the number of available extensions, then to
		 * retrieve the full extension list.
		 *
		 * @return A vector of VkExtensionProperties containing all available
		 * instance extensions. Returns an empty vector if enumeration fails at
		 * any step.
		 *
		 * @note The function queries extensions specifically for the
		 * "VK_LAYER_KHRONOS_validation" layer.
		 */
		std::vector<VkExtensionProperties> getInstanceExtensions() const;

		private:
		/**
		 * @brief Fills @p layer with the running passthrough layer.
		 *
		 * Returns false when AR is off or the passthrough layer handle is not
		 * usable, so callers do not have to repeat the three checks.
		 *
		 * @param layer Layer to fill, already typed.
		 * @return True when the layer must be submitted.
		 */
		[[nodiscard]] bool
			buildPassthroughLayer(XrCompositionLayerPassthroughFB &layer) const;

		/**
		 * @brief Ends the current OpenXR frame with @p layers.
		 *
		 * Shared by the skipped-frame path and the normal frame path so the
		 * environment blend mode and display time are set in one place.
		 *
		 * @param layers Composition layers to submit, in submission order.
		 * @return evan::Error::Ok on success, or a mapped error otherwise.
		 */
		Error submitFrame(std::span<XrCompositionLayerBaseHeader *> layers);

		/**
		 * @brief Creates an OpenXR instance with platform-specific extensions
		 * and configurations.
		 *
		 * Initializes the XrInstance by:
		 * - Collecting required instance extensions from the platform
		 * - Configuring XrInstanceCreateInfo with the extensions
		 * - Setting platform-specific creation parameters via Android-specific
		 * info
		 * - Creating the XR instance and logging any errors
		 *
		 * @param platform Reference to the IPlatform implementation providing
		 * required extensions and platform-specific OpenXR instance creation
		 * information
		 *
		 * @note The function uses dynamic_cast which may return nullptr.
		 * Consider adding null pointer checks before dereferencing the casted
		 * pointer.
		 *
		 * @see xrCreateInstance
		 * @see XrInstanceCreateInfo
		 */
		void createXrInstance(const IPlatform &platform);

		/**
		 * @brief Retrieves the OpenXR system ID for the head-mounted display
		 * form factor.
		 *
		 * Initializes the system information structure with the appropriate
		 * form factor (XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY) and queries the
		 * OpenXR instance for a compatible system. The retrieved system ID is
		 * stored in the member variable _systemId for later use.
		 *
		 * @see xrGetSystem
		 * @see XrSystemGetInfo
		 */
		void getSystem();

		/**
		 * @brief Creates an OpenXR session for the selected system.
		 *
		 * This method initializes the session creation information structure
		 * with the selected system ID and any required graphics binding
		 * information. It then creates the session using the OpenXR runtime and
		 * stores the session handle in the member variable _session for
		 * managing the XR experience.
		 */
		void createSession();

		/**
		 * @brief Retrieves the required Vulkan instance extensions for OpenXR.
		 *
		 * Queries available instance extensions and filters them to return only
		 * those that are required for debugging and validation purposes.
		 * Specifically, this method identifies and returns the following
		 * extensions if available:
		 * - VK_EXT_DEBUG_UTILS_EXTENSION_NAME: For debug utility functions
		 * - VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME: For validation layer
		 * features
		 *
		 * @return std::vector<const char*> A vector of C-strings containing the
		 * names of required instance extensions that are available on the
		 * current system. The vector may be empty if none of the required
		 * extensions are available.
		 *
		 * @note The returned pointers are valid only while the extension data
		 * remains in memory. Callers should not assume the pointers remain
		 * valid after subsequent calls to getInstanceExtensions().
		 */
		std::vector<const char *> getRequiredInstanceExtensions() const;

		/**
		 * Retrieves the required instance extensions for Android in the OpenXR
		 * device backend.
		 *
		 * This function filters and returns a list of available Vulkan layers
		 * that match the KHRONOS validation layer. It is specifically used to
		 * configure the OpenXR instance with the appropriate validation layers
		 * on Android platforms.
		 *
		 */
		std::vector<const char *> getRequiredInstanceExtensionsAndroid();

		/**
		 * @brief Retrieves the required instance extensions for Windows in the
		 * OpenXR device backend.
		 *
		 * This function filters and returns a list of available Vulkan layers
		 * that match the KHRONOS validation layer. It is specifically used to
		 * configure the OpenXR instance with the appropriate validation layers
		 * on Windows platforms.
		 *
		 */
		std::vector<const char *> getRequiredInstanceExtensionsWindows();

		/**
		 * @brief Caches the available instance extensions.
		 *
		 * This method enumerates all available instance extensions and stores
		 * them in the _availableXrExtensions member variable for later use.
		 */
		void cacheInstanceExtensions();

		/**
		 * @brief Resolves and stores the AR extension functions.
		 *
		 * Missing functions stay null and are logged, so runtimes without an
		 * AR extension boot normally and report the capability as unsupported.
		 */
		void loadExtensionFunctions();

		/**
		 * @brief Enumerates and stores the environment blend modes.
		 *
		 * Uses the selected view configuration and keeps the VR default
		 * opaque when the runtime supports it.
		 */
		void detectEnvironmentBlendModes();

		/**
		 * The primary view configuration type selected for this OpenXR system,
		 * chosen by enumerating the configurations supported by the runtime.
		 */
		XrViewConfigurationType _viewConfigurationType =
			XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;

		/**
		 * @brief The Vulkan API version the OpenXR Vulkan instance was
		 * actually created with.
		 *
		 * Normally the runtime's maximum supported version, or its minimum
		 * when the maximum is unavailable. Decides whether the core 1.1
		 * feature queries (and multiview) can be used.
		 */
		uint32_t _vulkanApiVersion = VK_API_VERSION_1_0;

		/**
		 * A copy of the user-configurable OpenXR options taken from the
		 * platform when the backend is constructed.
		 */
		OpenXrOptions _openXrOptions;

		/**
		 * A list of all available OpenXR instance extensions.
		 */
		std::vector<XrExtensionInfo> _availableXrExtensions;

		/**
		 * The AR extension functions resolved for this OpenXR instance.
		 */
		XrInstanceFunctions _instanceFunctions;

		/**
		 * The environment blend modes reported by the runtime for the selected
		 * view configuration.
		 */
		std::vector<XrEnvironmentBlendMode> _supportedEnvironmentBlendModes;

		/**
		 * The environment blend mode of the OpenXR system, which defines how
		 * the virtual content is blended with the real-world environment. This
		 * value is determined by querying the OpenXR runtime and is used to
		 * configure rendering and compositing behavior for the XR application.
		 */
		XrEnvironmentBlendMode _environmentBlendMode =
			XR_ENVIRONMENT_BLEND_MODE_OPAQUE;

		/**
		 * @brief Whether the runtime reports passthrough hardware support.
		 */
		bool _systemSupportsPassthrough = false;

		/**
		 * @brief The OpenXR passthrough interface for AR functionality.
		 */
		std::unique_ptr<XrPassthrough> _passthrough;

		/**
		 * @brief The AR lifecycle manager for handling AR session states and
		 * transitions.
		 *
		 * This member variable is responsible for managing the lifecycle of
		 * AR sessions, including starting, stopping, and transitioning between
		 * different AR states. It encapsulates the functionality required to
		 * handle AR-specific events and state changes within the OpenXR
		 * environment, ensuring that the application can respond appropriately
		 * to changes in the AR session state.
		 */
		ARLifecycle _arLifecycle;
	};
}	 // namespace evan
