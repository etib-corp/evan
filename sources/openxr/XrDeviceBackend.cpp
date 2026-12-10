/*
** ETIB PROJECT, 2026
** evan
** File description:
** XrDeviceBackend
*/

#include "evan/openxr/XrDeviceBackend.hpp"
#include "evan/openxr/XrError.hpp"
#include "evan/openxr/XrSwapchainContext.hpp"
#include "evan/CheckedCast.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

namespace
{
	/**
	 * @brief Human-readable name of an environment blend mode.
	 */
	std::string_view
		environmentBlendModeToString(XrEnvironmentBlendMode mode) noexcept
	{
		switch (mode) {
			case XR_ENVIRONMENT_BLEND_MODE_OPAQUE:
				return "OPAQUE";
			case XR_ENVIRONMENT_BLEND_MODE_ADDITIVE:
				return "ADDITIVE";
			case XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND:
				return "ALPHA_BLEND";
			default:
				return "UNKNOWN";
		}
	}
}	 // namespace

evan::XrDeviceBackend::XrDeviceBackend(const IPlatform &platform)
{
	this->getLogger().info() << "Initializing XrDeviceBackend";

	Version appVersion(0, 1, 0);
	createXrInstance(platform);
	this->cacheInstanceExtensions();
	this->loadExtensionFunctions();
	getSystem();

	const IXrPlatform &xrPlatform =
		evan::checkedCast<const IXrPlatform>(platform);
	_openXrOptions = xrPlatform.getOpenXrOptions();

	const auto viewConfigurations = enumerateViewConfigurationTypes();
	if (!viewConfigurations.empty()) {
		_viewConfigurationType =
			selectViewConfigurationType(viewConfigurations);
	}
	this->detectEnvironmentBlendModes();

	this->createInstance(platform, "Evan", appVersion);
	this->pickPhysicalDevice();
	this->createLogicalDevice();
	this->createSession();

	if (_session != XR_NULL_HANDLE && _instanceFunctions.hasPassthrough()
		&& _systemSupportsPassthrough) {
		_passthrough = std::make_unique<evan::XrPassthrough>(
			_session, _instanceFunctions.passthrough);
	}

	this->createVisualizedSpace();

	_handActionSubactionPath[LEFT_HAND_INDEX] =
		InteractionProfile::stringToPath(_XrInstance, "/user/hand/left");
	_handActionSubactionPath[RIGHT_HAND_INDEX] =
		InteractionProfile::stringToPath(_XrInstance, "/user/hand/right");
	_actionManager = std::make_unique<evan::XrManageActions>(*this);
}

evan::XrDeviceBackend::~XrDeviceBackend()
{
	this->getLogger().info() << "Destroying XrDeviceBackend";

	this->getLogger().info() << "Waiting for device to be idle before cleanup";
	vkDeviceWaitIdle(_device);

	if (_device != VK_NULL_HANDLE) {
		this->getLogger().info() << "Destroying Vulkan device";
		vkDestroyDevice(_device, nullptr);
	}
	if (_session != XR_NULL_HANDLE) {
		this->getLogger().info() << "Destroying OpenXR session";
		xrDestroySession(_session);
	}

	this->getLogger().info() << "Destroying Vulkan instance";
	vkDestroyInstance(_VkInstance, nullptr);

	if (_XrInstance != XR_NULL_HANDLE) {
		this->getLogger().info() << "Destroying OpenXR instance";
		xrDestroyInstance(_XrInstance);
	}
}

////////////////////
// Public Methods //
////////////////////

evan::Error
	evan::XrDeviceBackend::preprocessFrame(ASwapchainContext &swapchainContext)
{
	this->getLogger().info() << "Preprocessing frame for OpenXR session";

	if (!_sessionRunning) {
		this->getLogger().warning()
			<< "Cannot preprocess frame: XR session is not running";
		return Error::NotReady;
	}
	XrFrameState frameState { XR_TYPE_FRAME_STATE };
	XrFrameWaitInfo frameWaitInfo {
		.type = XR_TYPE_FRAME_WAIT_INFO,
	};
	XrResult result = xrWaitFrame(_session, &frameWaitInfo, &frameState);
	if (result != XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to wait for OpenXR frame: " << result;
		return mapXrResult(result);
	}
	XrFrameBeginInfo frameBeginInfo { XR_TYPE_FRAME_BEGIN_INFO };
	result = xrBeginFrame(_session, &frameBeginInfo);
	if (result != XR_SUCCESS) {
		this->getLogger().error() << "Failed to begin OpenXR frame: " << result;
		return mapXrResult(result);
	}
	_predictedDisplayTime = frameState.predictedDisplayTime;
	if (frameState.shouldRender == XR_FALSE) {
		XrCompositionLayerPassthroughFB passthroughLayer {
			XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB
		};
		std::array<XrCompositionLayerBaseHeader *, 1> layers {};
		uint32_t layerCount = 0;

		if (this->buildPassthroughLayer(passthroughLayer)) {
			layers[layerCount++] =
				reinterpret_cast<XrCompositionLayerBaseHeader *>(
					&passthroughLayer);
		}

		// A skipped frame must still be submitted, with the passthrough layer
		// only, so the runtime keeps its passthrough view alive.
		(void)this->submitFrame(
			std::span<XrCompositionLayerBaseHeader *>(layers.data(),
													  layerCount));
		return Error::NotReady;
	}
	XrViewState viewState { XR_TYPE_VIEW_STATE };
	uint32_t viewCount = 0;
	XrViewLocateInfo viewLocateInfo { XR_TYPE_VIEW_LOCATE_INFO };
	viewLocateInfo.viewConfigurationType = _viewConfigurationType;
	viewLocateInfo.displayTime			 = _predictedDisplayTime;
	viewLocateInfo.space				 = _space;
	auto &xrContext =
		evan::checkedCast<evan::XrSwapchainContext>(swapchainContext);
	std::vector<XrView> &views = xrContext._views;
	XrResult locateResult = xrLocateViews(_session, &viewLocateInfo, &viewState,
										  static_cast<uint32_t>(views.size()),
										  &viewCount, views.data());
	if (locateResult != XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to locate OpenXR views: " << locateResult;
		return mapXrResult(locateResult);
	}

	dynamic_cast<evan::XrSwapchainContext &>(swapchainContext).syncViewSet();
	return Error::Ok;
}

evan::Error evan::XrDeviceBackend::processFrame(VkPresentInfoKHR presentInfo,
												ASwapchainImage &swapchainImage)
{
	this->getLogger().info() << "Processing frame for OpenXR session";

	auto &xrImage = evan::checkedCast<evan::XrSwapchainImage>(swapchainImage);
	XrSwapchain swapchain = xrImage._swapchain;
	XrSwapchainImageReleaseInfo releaseInfo {
		XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO
	};
	XrResult result = xrReleaseSwapchainImage(swapchain, &releaseInfo);
	if (result != XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to release OpenXR swapchain image: " << result;
		return mapXrResult(result);
	}
	return Error::Ok;
}

evan::Error
	evan::XrDeviceBackend::postprocessFrame(ASwapchainContext &swapchainContext)
{
	this->getLogger().info() << "Postprocessing frame for OpenXR session";

	auto &xrContext =
		evan::checkedCast<evan::XrSwapchainContext>(swapchainContext);
	xrContext.updateProjectionLayerViews();
	auto &projectionLayerViews = xrContext.getProjectionLayerViews();
	XrCompositionLayerProjection projectionLayer {
		XR_TYPE_COMPOSITION_LAYER_PROJECTION
	};
	projectionLayer.layerFlags =
		XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
	projectionLayer.space = _space;
	projectionLayer.viewCount =
		static_cast<uint32_t>(projectionLayerViews.size());
	projectionLayer.views = projectionLayerViews.data();
	const bool arEnabled = isAREnabled();
	XrCompositionLayerPassthroughFB passthroughLayer {
		XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB
	};
	const bool submitPassthrough =
		this->buildPassthroughLayer(passthroughLayer);

	// Passthrough is the background: submit it before the projection layer.
	std::array<XrCompositionLayerBaseHeader *, 2> layers {};
	uint32_t layerCount = 0;
	if (submitPassthrough) {
		layers[layerCount++] =
			reinterpret_cast<XrCompositionLayerBaseHeader *>(&passthroughLayer);
	}
	if (projectionLayer.viewCount > 0) {
		layers[layerCount++] =
			reinterpret_cast<XrCompositionLayerBaseHeader *>(&projectionLayer);
	}

	if (arEnabled && !submitPassthrough) {
		this->getLogger().warning()
			<< "AR is enabled but the passthrough layer is not running; "
			   "submitting projection only.";
	}

	return this->submitFrame(std::span<XrCompositionLayerBaseHeader *>(
		layers.data(), layerCount));
}

bool evan::XrDeviceBackend::buildPassthroughLayer(
	XrCompositionLayerPassthroughFB &layer) const
{
	if (!isAREnabled() || _passthrough == nullptr) {
		return false;
	}

	const XrPassthroughLayerFB handle = _passthrough->getLayer();
	if (handle == XR_NULL_HANDLE) {
		return false;
	}

	layer.layerFlags  = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
	layer.space		  = XR_NULL_HANDLE;
	layer.layerHandle = handle;
	return true;
}

evan::Error evan::XrDeviceBackend::submitFrame(
	std::span<XrCompositionLayerBaseHeader *> layers)
{
	XrFrameEndInfo frameEndInfo { XR_TYPE_FRAME_END_INFO };
	frameEndInfo.displayTime		  = _predictedDisplayTime;
	frameEndInfo.environmentBlendMode = _environmentBlendMode;
	frameEndInfo.layerCount = static_cast<uint32_t>(layers.size());
	frameEndInfo.layers		= layers.empty() ? nullptr : layers.data();

	const XrResult result = xrEndFrame(_session, &frameEndInfo);
	if (result != XR_SUCCESS) {
		this->getLogger().error() << "Failed to end OpenXR frame: " << result;
		return mapXrResult(result);
	}
	return Error::Ok;
}

evan::QueueFamilyIndices evan::XrDeviceBackend::findQueueFamilies()
{
	this->getLogger().info() << "Finding queue families for OpenXR session";
	QueueFamilyIndices indices = {};
	uint32_t queueFamilyCount  = 0;

	vkGetPhysicalDeviceQueueFamilyProperties(_physicalDevice, &queueFamilyCount,
											 nullptr);

	std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
	vkGetPhysicalDeviceQueueFamilyProperties(_physicalDevice, &queueFamilyCount,
											 queueFamilies.data());
	int i = 0;
	for (const auto &queueFamily: queueFamilies) {
		if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
			indices.graphicsFamily = i;
			break;
		}
		i++;
	}

	return indices;
}

uint32_t evan::XrDeviceBackend::countSwapchainFormats() const
{
	uint32_t swapchainFormatCount = 0;
	xrEnumerateSwapchainFormats(_session, 0, &swapchainFormatCount, nullptr);
	return swapchainFormatCount;
}

std::vector<int64_t> evan::XrDeviceBackend::enumerateSwapchainFormats(
	uint32_t swapchainFormatCount) const
{
	this->getLogger().info()
		<< "Enumerating swapchain formats for OpenXR session";

	std::vector<int64_t> swapchainFormats(swapchainFormatCount);
	xrEnumerateSwapchainFormats(_session, swapchainFormatCount,
								&swapchainFormatCount, swapchainFormats.data());
	return swapchainFormats;
}

std::vector<XrViewConfigurationView>
	evan::XrDeviceBackend::enumerateViewConfigurations() const
{
	this->getLogger().info()
		<< "Enumerating view configurations for OpenXR session";

	uint32_t viewConfigurationCount = 0;
	xrEnumerateViewConfigurationViews(_XrInstance, _systemId,
									  _viewConfigurationType, 0,
									  &viewConfigurationCount, nullptr);

	if (viewConfigurationCount == 0) {
		this->getLogger().error()
			<< "No view configurations found for the OpenXR system.";
		return {};
	}
	std::vector<XrViewConfigurationView> viewConfigurations(
		viewConfigurationCount, { XR_TYPE_VIEW_CONFIGURATION_VIEW });
	xrEnumerateViewConfigurationViews(
		_XrInstance, _systemId, _viewConfigurationType, viewConfigurationCount,
		&viewConfigurationCount, viewConfigurations.data());
	return viewConfigurations;
}

std::vector<XrViewConfigurationType>
	evan::XrDeviceBackend::enumerateViewConfigurationTypes() const
{
	this->getLogger().info()
		<< "Enumerating view configuration types for OpenXR system";

	uint32_t viewConfigurationCount = 0;
	XrResult result					= xrEnumerateViewConfigurations(
		_XrInstance, _systemId, 0, &viewConfigurationCount, nullptr);
	if (result != XR_SUCCESS || viewConfigurationCount == 0) {
		this->getLogger().error()
			<< "Failed to enumerate view configuration types: " << result;
		return {};
	}

	std::vector<XrViewConfigurationType> viewConfigurations(
		viewConfigurationCount);
	result = xrEnumerateViewConfigurations(
		_XrInstance, _systemId, viewConfigurationCount, &viewConfigurationCount,
		viewConfigurations.data());
	if (result != XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to enumerate view configuration types: " << result;
		return {};
	}
	viewConfigurations.resize(viewConfigurationCount);
	return viewConfigurations;
}

XrViewConfigurationType evan::XrDeviceBackend::selectViewConfigurationType(
	const std::vector<XrViewConfigurationType> &configurations)
{
	for (const auto configuration: configurations) {
		if (configuration == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO) {
			return configuration;
		}
	}
	for (const auto configuration: configurations) {
		if (configuration == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_MONO) {
			return configuration;
		}
	}
	if (!configurations.empty()) {
		return configurations.front();
	}
	return XR_VIEW_CONFIGURATION_TYPE_PRIMARY_MONO;
}

std::vector<std::shared_ptr<utility::event::Event>>
	evan::XrDeviceBackend::pollActions()
{
	this->getLogger().info() << "Polling actions for OpenXR session";

	if (!_sessionRunning) {
		this->getLogger().warning()
			<< "Cannot poll actions: XR session is not running";
		return {};
	}
	if (_actionManager) {
		return _actionManager->pollActions(*this);
	}
	this->getLogger().warning()
		<< "Action manager is not initialized, cannot poll actions";
	return {};
}

///////////////////////
// Protected Methods //
///////////////////////

void evan::XrDeviceBackend::createInstance(const IPlatform &platform,
										   const std::string &appName,
										   Version &appVersion)
{
	this->getLogger().info() << "Creating OpenXR instance for XrDeviceBackend";

	XrGraphicsRequirementsVulkan2KHR graphicsRequirements {};
	PFN_xrGetVulkanGraphicsRequirements2KHR getVulkanGraphicsRequirements2KHR =
		nullptr;
	PFN_xrCreateVulkanInstanceKHR createVulkanInstanceKHR = nullptr;
	std::vector<const char *> extensions;
	std::vector<const char *> layers;

	graphicsRequirements.type = XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR;
	if (xrGetInstanceProcAddr(_XrInstance,
							  "xrGetVulkanGraphicsRequirements2KHR",
							  reinterpret_cast<PFN_xrVoidFunction *>(
								  &getVulkanGraphicsRequirements2KHR))
		!= XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to get xrGetVulkanGraphicsRequirements2KHR "
			   "function pointer.";
		return;
	}
	XrResult xrResult = getVulkanGraphicsRequirements2KHR(
		_XrInstance, _systemId, &graphicsRequirements);
	if (xrResult != XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to query Vulkan graphics requirements through OpenXR.";
		return;
	}
	if (xrGetInstanceProcAddr(
			_XrInstance, "xrCreateVulkanInstanceKHR",
			reinterpret_cast<PFN_xrVoidFunction *>(&createVulkanInstanceKHR))
		!= XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to get xrCreateVulkanInstanceKHR function pointer.";
		return;
	}

	VkApplicationInfo appInfo {};
	appInfo.sType			   = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	appInfo.pApplicationName   = appName.c_str();
	appInfo.applicationVersion = appVersion.to_uint32_t();
	appInfo.pEngineName		   = "evan";
	appInfo.engineVersion	   = VK_MAKE_VERSION(0, 1, 0);
	// Ask for the newest API version the runtime supports: the core 1.1
	// feature queries and the multiview feature struct require an effective
	// 1.1 instance. If the loader cannot provide it, retry at the runtime's
	// minimum below.
	appInfo.apiVersion = graphicsRequirements.maxApiVersionSupported;

	if (enableValidationLayers) {
		this->getLogger().info()
			<< "Enabling validation layers for OpenXR Vulkan instance";
		extensions = this->getRequiredInstanceExtensions();
		if (!extensions.empty()) {
			this->getLogger().info() << "Adding required instance extensions "
										"for OpenXR Vulkan instance";
			layers = this->getRequiredInstanceExtensionsAndroid();
		}
	}

	VkInstanceCreateInfo createInfo {};
	createInfo.sType				 = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	createInfo.pApplicationInfo		 = &appInfo;
	createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
	createInfo.ppEnabledExtensionNames = extensions.data();
	createInfo.enabledLayerCount	   = static_cast<uint32_t>(layers.size());
	createInfo.ppEnabledLayerNames	   = layers.data();

	XrVulkanInstanceCreateInfoKHR vulkanCreateInfoKHR {};
	vulkanCreateInfoKHR.type = XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR;
	vulkanCreateInfoKHR.vulkanCreateInfo	   = &createInfo;
	vulkanCreateInfoKHR.systemId			   = _systemId;
	vulkanCreateInfoKHR.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;

	VkResult result = VK_SUCCESS;
	createVulkanInstanceKHR(_XrInstance, &vulkanCreateInfoKHR, &_VkInstance,
							&result);
	if (result != VK_SUCCESS
		&& graphicsRequirements.maxApiVersionSupported
			!= graphicsRequirements.minApiVersionSupported) {
		this->getLogger().warning()
			<< "Failed to create the Vulkan instance at the runtime's maximum "
			   "API version "
			<< VK_VERSION_MAJOR(graphicsRequirements.maxApiVersionSupported)
			<< "."
			<< VK_VERSION_MINOR(graphicsRequirements.maxApiVersionSupported)
			<< " (VkResult: " << result
			<< "). Retrying at the minimum supported version...";
		appInfo.apiVersion = graphicsRequirements.minApiVersionSupported;
		result			   = VK_SUCCESS;
		createVulkanInstanceKHR(_XrInstance, &vulkanCreateInfoKHR, &_VkInstance,
								&result);
	}
	if (result != VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to create Vulkan instance through OpenXR.";
		return;
	}
	_vulkanApiVersion = appInfo.apiVersion;
	this->getLogger().info()
		<< "Successfully created Vulkan instance through OpenXR with API "
		   "version "
		<< VK_VERSION_MAJOR(_vulkanApiVersion) << "."
		<< VK_VERSION_MINOR(_vulkanApiVersion) << ".";
}

void evan::XrDeviceBackend::createLogicalDevice()
{
	this->getLogger().info()
		<< "Creating Vulkan logical device for OpenXR session";

	if (_physicalDevice == VK_NULL_HANDLE) {
		this->getLogger().error() << "Invalid Vulkan physical device provided.";
		return;
	}

	PFN_xrCreateVulkanDeviceKHR createVulkanDeviceKHR = nullptr;

	if (xrGetInstanceProcAddr(
			_XrInstance, "xrCreateVulkanDeviceKHR",
			reinterpret_cast<PFN_xrVoidFunction *>(&createVulkanDeviceKHR))
		!= XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to get xrCreateVulkanDeviceKHR function pointer.";
		return;
	}
	evan::QueueFamilyIndices indices = findQueueFamilies();
	if (!indices.graphicsFamily.has_value()) {
		this->getLogger().error()
			<< "Failed to find required queue families for the Vulkan device.";
		return;
	}

	float queuePriority = 1.0f;
	VkDeviceQueueCreateInfo queueCreateInfo {};
	queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queueCreateInfo.queueFamilyIndex = indices.graphicsFamily.value();
	queueCreateInfo.queueCount		 = 1;
	queueCreateInfo.pQueuePriorities = &queuePriority;

	VkPhysicalDeviceFeatures deviceFeatures {};

#ifdef DEV
	deviceFeatures.fillModeNonSolid = VK_TRUE;
#endif

	// Multiview is opt-in: enable it only when the device and the application
	// mode allow it, and keep the two-pass path as the fallback otherwise.
	// The feature must be enabled whenever the installed shaders use the
	// ViewIndex input, even for single-view render passes, because the SPIR-V
	// MultiView capability requires it.
	VkPhysicalDeviceMultiviewFeatures multiviewFeatures {};
	multiviewFeatures.sType =
		VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES;

	const bool multiviewAvailable = multiviewMode() != MultiviewMode::Off
		&& queryMultiviewSupport(_physicalDevice, _vulkanApiVersion);
	if (multiviewAvailable) {
		multiviewFeatures.multiview = VK_TRUE;
		_multiviewSupported			= true;
		this->getLogger().info()
			<< "Enabling the multiview feature on the Vulkan device.";
	} else if (multiviewMode() == MultiviewMode::On) {
		this->getLogger().error()
			<< "EVAN_MULTIVIEW=on but the device does not support the "
			   "multiview feature (or the instance is older than Vulkan "
			   "1.1). Continuing without multiview.";
	}

	VkDeviceCreateInfo createInfo {};
	createInfo.sType				= VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	createInfo.pQueueCreateInfos	= &queueCreateInfo;
	createInfo.queueCreateInfoCount = 1;
	createInfo.pEnabledFeatures		= &deviceFeatures;
	createInfo.pNext = _multiviewSupported ? &multiviewFeatures : nullptr;

	XrVulkanDeviceCreateInfoKHR vulkanDeviceCreateInfoKHR {};
	vulkanDeviceCreateInfoKHR.type	   = XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR;
	vulkanDeviceCreateInfoKHR.systemId = _systemId;
	vulkanDeviceCreateInfoKHR.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
	vulkanDeviceCreateInfoKHR.vulkanCreateInfo		 = &createInfo;
	vulkanDeviceCreateInfoKHR.vulkanPhysicalDevice	 = _physicalDevice;

	VkResult result = VK_SUCCESS;
	createVulkanDeviceKHR(_XrInstance, &vulkanDeviceCreateInfoKHR, &_device,
						  &result);
	if (result != VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to create Vulkan device through OpenXR.";
		return;
	}
	this->getLogger().info()
		<< "Successfully created Vulkan device through OpenXR";
}

void evan::XrDeviceBackend::pickPhysicalDevice()
{
	this->getLogger().info()
		<< "Picking Vulkan physical device for OpenXR session";

	if (_VkInstance == VK_NULL_HANDLE) {
		this->getLogger().error() << "Invalid Vulkan instance provided.";
		return;
	}
	PFN_xrGetVulkanGraphicsDevice2KHR getVulkanGraphicsDevice2KHR = nullptr;
	XrVulkanGraphicsDeviceGetInfoKHR deviceGetInfo {};

	if (xrGetInstanceProcAddr(_XrInstance, "xrGetVulkanGraphicsDevice2KHR",
							  reinterpret_cast<PFN_xrVoidFunction *>(
								  &getVulkanGraphicsDevice2KHR))
		!= XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to get xrGetVulkanGraphicsDevice2KHR function pointer.";
		return;
	}

	deviceGetInfo.type			 = XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR;
	deviceGetInfo.systemId		 = _systemId;
	deviceGetInfo.vulkanInstance = _VkInstance;

	if (getVulkanGraphicsDevice2KHR(_XrInstance, &deviceGetInfo,
									&_physicalDevice)
		!= XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to get Vulkan physical device through OpenXR.";
		return;
	}
	this->getLogger().info()
		<< "Successfully obtained Vulkan physical device through OpenXR";
}

void evan::XrDeviceBackend::createVisualizedSpace()
{
	this->getLogger().info()
		<< "Creating visualized reference space for OpenXR session";

	XrReferenceSpaceCreateInfo spaceCreateInfo {
		XR_TYPE_REFERENCE_SPACE_CREATE_INFO
	};
	spaceCreateInfo.referenceSpaceType	 = XR_REFERENCE_SPACE_TYPE_STAGE;
	spaceCreateInfo.poseInReferenceSpace = { { 0, 0, 0, 1 }, { 0, 0, 0 } };

	XrResult result =
		xrCreateReferenceSpace(_session, &spaceCreateInfo, &_space);
	if (result != XR_SUCCESS) {
		spaceCreateInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
		result = xrCreateReferenceSpace(_session, &spaceCreateInfo, &_space);
		if (result != XR_SUCCESS) {
			this->getLogger().error()
				<< "Failed to create OpenXR reference space.";
			return;
		}
	}
	this->getLogger().info()
		<< "Successfully created visualized reference space for OpenXR session";
}

std::vector<VkExtensionProperties>
	evan::XrDeviceBackend::getInstanceExtensions() const
{
	uint32_t extensionCount = 0;
	std::vector<VkExtensionProperties> extensions;
	std::string layerName = "VK_LAYER_KHRONOS_validation";

	if (vkEnumerateInstanceExtensionProperties(layerName.c_str(),
											   &extensionCount, nullptr)
		!= VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to enumerate OpenXR instance extension properties.";
		return extensions;
	}

	extensions.resize(extensionCount);
	if (vkEnumerateInstanceExtensionProperties(
			layerName.c_str(), &extensionCount, extensions.data())
		!= VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to enumerate OpenXR instance extension properties.";
		return {};
	}

	return extensions;
}

evan::Error evan::XrDeviceBackend::applyARPreference()
{
	if (!_sessionRunning) {
		if (_arLifecycle.preferred()) {
			// Accepted but not applicable yet: keep it for the next READY.
			this->getLogger().info()
				<< "AR preference saved; the session is not running yet.";
			return Error::NotReady;
		}
		// Passthrough cannot run without a session; STOPPING already stopped
		// it while the session was still valid.
		_arLifecycle.setPassthroughRunning(false);
		return Error::Ok;
	}

	switch (_arLifecycle.nextStep(_sessionRunning)) {
		case ARLifecycle::Step::None:
			return Error::Ok;
		case ARLifecycle::Step::Stop: {
			const Error result =
				_passthrough != nullptr ? _passthrough->stop() : Error::Ok;
			_arLifecycle.setPassthroughRunning(false);
			return result;
		}
		case ARLifecycle::Step::Start: {
			if (_passthrough == nullptr || !isARSupported()) {
				return Error::Unsupported;
			}
			const Error result = _passthrough->start();
			_arLifecycle.setPassthroughRunning(_passthrough->isRunning());
			return result;
		}
	}
	return Error::Ok;
}

void evan::XrDeviceBackend::onSessionRunning(bool running)
{
	_sessionRunning = running;
	(void)this->applyARPreference();
}

bool evan::XrDeviceBackend::isExtensionSupported(
	std::string_view name) const noexcept
{
	return evan::XrExtensions::isExtensionSupported(_availableXrExtensions,
													name);
}

bool evan::XrDeviceBackend::hasPassthroughExtension() const noexcept
{
	return isExtensionSupported("XR_KHR_composition_layer_passthrough")
		|| isExtensionSupported("XR_FB_passthrough");
}

const std::vector<evan::XrExtensionInfo> &
	evan::XrDeviceBackend::getAvailableExtensions() const noexcept
{
	return _availableXrExtensions;
}

const evan::XrInstanceFunctions &
	evan::XrDeviceBackend::getInstanceFunctions() const noexcept
{
	return _instanceFunctions;
}

const std::vector<XrEnvironmentBlendMode> &
	evan::XrDeviceBackend::getSupportedEnvironmentBlendModes() const noexcept
{
	return _supportedEnvironmentBlendModes;
}

bool evan::XrDeviceBackend::supportsEnvironmentBlendMode(
	XrEnvironmentBlendMode mode) const noexcept
{
	return std::find(_supportedEnvironmentBlendModes.begin(),
					 _supportedEnvironmentBlendModes.end(), mode)
		!= _supportedEnvironmentBlendModes.end();
}

bool evan::XrDeviceBackend::isARCapable() const noexcept
{
	return hasPassthroughExtension()
		&& (supportsEnvironmentBlendMode(XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND)
			|| supportsEnvironmentBlendMode(
				XR_ENVIRONMENT_BLEND_MODE_ADDITIVE));
}

bool evan::XrDeviceBackend::isARSupported() const noexcept
{
	// The passthrough subsystem is only created when the session, the
	// extension, the loaded functions and the system all support it, so its
	// presence is the single capability check.
	return _passthrough != nullptr;
}

bool evan::XrDeviceBackend::isAREnabled() const noexcept
{
	return _arLifecycle.passthroughRunning();
}

evan::Error evan::XrDeviceBackend::setAREnabled(bool enabled)
{
	if (enabled && !isARSupported()) {
		return Error::Unsupported;
	}

	_arLifecycle.request(enabled);
	return this->applyARPreference();
}

evan::XrPassthrough *evan::XrDeviceBackend::getPassthrough() noexcept
{
	return _passthrough.get();
}

evan::Error
	evan::XrDeviceBackend::setEnvironmentBlendMode(XrEnvironmentBlendMode mode)
{
	if (!supportsEnvironmentBlendMode(mode)) {
		this->getLogger().warning()
			<< "Environment blend mode " << environmentBlendModeToString(mode)
			<< " is not supported by the runtime.";
		return Error::Unsupported;
	}
	_environmentBlendMode = mode;
	return Error::Ok;
}

XrEnvironmentBlendMode
	evan::XrDeviceBackend::getEnvironmentBlendMode() const noexcept
{
	return _environmentBlendMode;
}

XrEnvironmentBlendMode evan::XrDeviceBackend::selectDefaultEnvironmentBlendMode(
	std::span<const XrEnvironmentBlendMode> supported) noexcept
{
	for (const auto mode: supported) {
		if (mode == XR_ENVIRONMENT_BLEND_MODE_OPAQUE) {
			return mode;
		}
	}
	if (!supported.empty()) {
		return supported.front();
	}
	return XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
}

/////////////////////
// Private Methods //
/////////////////////

void evan::XrDeviceBackend::createXrInstance(const IPlatform &platform)
{
	this->getLogger().info() << "Creating OpenXR instance for XrDeviceBackend";

	const std::vector<std::string> requiredExtensions =
		platform.getRequiredInstanceExtensions();

	const IXrPlatform &xrPlatform =
		evan::checkedCast<const IXrPlatform>(platform);

	auto createInstance = [&](const std::vector<std::string> &names) {
		std::vector<const char *> extensions;
		extensions.reserve(names.size());
		for (const auto &name: names) {
			extensions.push_back(name.c_str());
		}

		XrInstanceCreateInfo createInfo { XR_TYPE_INSTANCE_CREATE_INFO };
		createInfo.enabledExtensionCount =
			static_cast<uint32_t>(extensions.size());
		createInfo.enabledExtensionNames = extensions.data();
		createInfo.enabledApiLayerCount	 = 0;
		createInfo.enabledApiLayerNames	 = nullptr;
		std::strcpy(createInfo.applicationInfo.applicationName, "evan");
		createInfo.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
		createInfo.next = xrPlatform.getInstanceCreateInfo();

		return xrCreateInstance(&createInfo, &_XrInstance);
	};

	XrResult result = createInstance(requiredExtensions);
	if (result == XR_ERROR_EXTENSION_NOT_PRESENT) {
		this->getLogger().warning()
			<< "The runtime rejected an AR extension; retrying without AR "
			   "extensions.";

		std::vector<std::string> vrOnly;
		vrOnly.reserve(requiredExtensions.size());
		for (const auto &name: requiredExtensions) {
			if (!XrExtensions::isArExtensionName(name)) {
				vrOnly.push_back(name);
			}
		}

		if (vrOnly.size() != requiredExtensions.size()) {
			result = createInstance(vrOnly);
		}
	} else {
		this->getLogger().info() << "OpenXR instance extensions:";
		for (const auto &ext: requiredExtensions) {
			this->getLogger().info() << "[AR]  " << ext;
		}
	}

	if (result != XR_SUCCESS) {
		this->getLogger().error() << "Failed to create OpenXR instance.";
		return;
	}
	this->getLogger().info() << "Successfully created OpenXR instance";
}

void evan::XrDeviceBackend::getSystem()
{
	XrSystemGetInfo systemInfo { XR_TYPE_SYSTEM_GET_INFO };
	systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;

	XrResult result = xrGetSystem(_XrInstance, &systemInfo, &_systemId);
	if (result != XR_SUCCESS) {
		// TODO: Throw an exception or handle the error appropriately
		this->getLogger().error() << "Failed to get OpenXR system.";
		return;
	}

	XrSystemPassthroughProperties2FB passthroughProperties {
		XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES2_FB
	};
	const bool queryPassthrough = _instanceFunctions.hasPassthrough();

	XrSystemProperties properties { XR_TYPE_SYSTEM_PROPERTIES };
	if (queryPassthrough) {
		properties.next = &passthroughProperties;
	}

	result = xrGetSystemProperties(_XrInstance, _systemId, &properties);
	if (result != XR_SUCCESS) {
		this->getLogger().warning()
			<< "Failed to get OpenXR system properties.";
		_systemSupportsPassthrough = false;
		return;
	}

	_systemSupportsPassthrough = queryPassthrough
		&& (passthroughProperties.capabilities
			& XR_PASSTHROUGH_CAPABILITY_BIT_FB)
			!= 0;

	this->getLogger().info() << "OpenXR system: " << properties.systemName;
	this->getLogger().info() << "Passthrough support: "
							 << (_systemSupportsPassthrough ? "yes" : "no");
}

void evan::XrDeviceBackend::createSession()
{
	this->getLogger().info() << "Creating OpenXR session for XrDeviceBackend";

	XrSessionCreateInfo sessionCreateInfo			  = {};
	XrGraphicsBindingVulkan2KHR graphicsBindingVulkan = {};
	QueueFamilyIndices indices						  = findQueueFamilies();

	if (indices.graphicsFamily == std::nullopt) {
		this->getLogger().error() << "Failed to create OpenXR session: no "
									 "graphics queue family found.";
		return;
	}

	graphicsBindingVulkan.type			 = XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR;
	graphicsBindingVulkan.instance		 = _VkInstance;
	graphicsBindingVulkan.physicalDevice = _physicalDevice;
	graphicsBindingVulkan.device		 = _device;
	graphicsBindingVulkan.queueFamilyIndex = indices.graphicsFamily.value();

	sessionCreateInfo.type	   = XR_TYPE_SESSION_CREATE_INFO;
	sessionCreateInfo.next	   = &graphicsBindingVulkan;
	sessionCreateInfo.systemId = _systemId;

	if (xrCreateSession(_XrInstance, &sessionCreateInfo, &_session)
		!= XR_SUCCESS) {
		this->getLogger().error() << "Failed to create OpenXR session.";
		return;
	}
	this->getLogger().info() << "Successfully created OpenXR session";
}

std::vector<const char *>
	evan::XrDeviceBackend::getRequiredInstanceExtensions() const
{
	auto availableExtensions = getInstanceExtensions();
	std::vector<const char *> requiredExtensions;

	for (const auto &ext: availableExtensions) {
		if (std::strcmp(ext.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)
			== 0) {
			requiredExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
		} else if (std::strcmp(ext.extensionName,
							   VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME)
				   == 0) {
			requiredExtensions.push_back(
				VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
		}
	}
	return requiredExtensions;
}

std::vector<const char *>
	evan::XrDeviceBackend::getRequiredInstanceExtensionsAndroid()
{
	std::vector<const char *> availableLayers;

	for (const auto &layer: this->getAvailableLayers()) {
		if (std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
			availableLayers.emplace_back("VK_LAYER_KHRONOS_validation");
		}
	}
	return availableLayers;
}

void evan::XrDeviceBackend::cacheInstanceExtensions()
{
	XrResult result = XR_SUCCESS;
	_availableXrExtensions =
		evan::XrExtensions::enumerateInstanceExtensions(&result);

	if (result != XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to enumerate OpenXR instance extensions.";
		return;
	}

	this->getLogger().info()
		<< "OpenXR instance extensions: " << _availableXrExtensions.size();

	for (const auto &name: XrExtensions::arExtensionNames()) {
		if (XrExtensions::isExtensionSupported(_availableXrExtensions, name)) {
			this->getLogger().info() << "  " << name << " [available]";
		} else {
			this->getLogger().info() << "  " << name << " [missing]";
		}
	}
}

void evan::XrDeviceBackend::loadExtensionFunctions()
{
	XrExtensionLoadReport report;
	_instanceFunctions =
		evan::XrExtensions::loadInstanceFunctions(_XrInstance, &report);

	this->getLogger().info()
		<< "OpenXR extension functions loaded: " << report.loaded.size()
		<< ", missing: " << report.missing.size();

	for (const auto &name: report.missing) {
		this->getLogger().warning() << "  " << name << " [missing]";
	}
	for (const auto &name: report.loaded) {
		this->getLogger().info() << "  " << name << " [loaded]";
	}
}

void evan::XrDeviceBackend::detectEnvironmentBlendModes()
{
	std::uint32_t count = 0;
	XrResult result		= xrEnumerateEnvironmentBlendModes(
		_XrInstance, _systemId, _viewConfigurationType, 0, &count, nullptr);

	if (result != XR_SUCCESS || count == 0) {
		this->getLogger().warning()
			<< "No environment blend modes reported by the OpenXR runtime.";
		_supportedEnvironmentBlendModes = { XR_ENVIRONMENT_BLEND_MODE_OPAQUE };
		_environmentBlendMode			= XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
		return;
	}

	std::vector<XrEnvironmentBlendMode> modes(count);
	result = xrEnumerateEnvironmentBlendModes(_XrInstance, _systemId,
											  _viewConfigurationType, count,
											  &count, modes.data());

	if (result == XR_ERROR_SIZE_INSUFFICIENT) {
		modes.resize(count);
		result = xrEnumerateEnvironmentBlendModes(_XrInstance, _systemId,
												  _viewConfigurationType, count,
												  &count, modes.data());
	}
	if (result != XR_SUCCESS) {
		this->getLogger().error()
			<< "Failed to enumerate environment blend modes.";
		_supportedEnvironmentBlendModes = { XR_ENVIRONMENT_BLEND_MODE_OPAQUE };
		_environmentBlendMode			= XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
		return;
	}

	modes.resize(count);
	_supportedEnvironmentBlendModes = std::move(modes);
	_environmentBlendMode =
		selectDefaultEnvironmentBlendMode(_supportedEnvironmentBlendModes);

	this->getLogger().info() << "OpenXR environment blend modes:";
	for (const auto mode: _supportedEnvironmentBlendModes) {
		this->getLogger().info() << "  " << environmentBlendModeToString(mode);
	}
	this->getLogger().info()
		<< "Selected environment blend mode: "
		<< environmentBlendModeToString(_environmentBlendMode);
}
