/*
** ETIB PROJECT, 2026
** evan
** File description:
** AndroidSurfacePlatform
*/

#include "evan/android/AndroidSurfacePlatform.hpp"

#include "evan/DeviceContext.hpp"
#include "evan/WindowSurfaceBackend.hpp"
#include "evan/WindowSwapchainContext.hpp"

#include <stdexcept>
#include <utility>

evan::AndroidSurfacePlatform::AndroidSurfacePlatform(
	ANativeWindow *window, std::filesystem::path cacheRoot)
	: _window(window)
	, _cacheRoot(std::move(cacheRoot))
{
	this->getLogger().info()
		<< "Initializing AndroidSurfacePlatform with native window "
		<< static_cast<const void *>(window);
}

////////////////////
// Public Methods //
////////////////////

void evan::AndroidSurfacePlatform::setNativeWindow(ANativeWindow *window)
{
	if (window != _window) {
		this->getLogger().info()
			<< "Updating AndroidSurfacePlatform native window to "
			<< static_cast<const void *>(window);
	}
	_window = window;
}

void evan::AndroidSurfacePlatform::requestClose()
{
	this->getLogger().info() << "AndroidSurfacePlatform close requested";
	_shouldClose = true;
}

std::vector<std::string>
	evan::AndroidSurfacePlatform::getRequiredInstanceExtensions() const
{
	std::vector<std::string> extensions = {
		VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
	};

	if (enableValidationLayers == true) {
		extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
	}
	return extensions;
}

bool evan::AndroidSurfacePlatform::shouldClose() const
{
	return _shouldClose;
}

std::vector<std::shared_ptr<utility::event::Event>>
	evan::AndroidSurfacePlatform::pollEvents(ADeviceBackend &deviceBackend)
{
	(void)deviceBackend;
	_lastError = Error::Ok;
	return {};
}

std::shared_ptr<evan::ADeviceBackend>
	evan::AndroidSurfacePlatform::createDeviceBackend() const
{
	this->getLogger().info()
		<< "Creating device backend for Android surface platform...";
	return std::make_shared<WindowSurfaceBackend>(*this);
}

std::shared_ptr<evan::ASwapchainContext>
	evan::AndroidSurfacePlatform::createSwapchainContext(
		const DeviceContext &deviceContext) const
{
	this->getLogger().info()
		<< "Creating swapchain context for Android surface platform...";
	auto swapchainContext =
		std::make_shared<WindowSwapchainContext>(deviceContext, *this);

	auto viewportSize = swapchainContext->getViewportSize();
	VkExtent2D extent { static_cast<uint32_t>(viewportSize.x),
						static_cast<uint32_t>(viewportSize.y) };

	utility::graphic::ViewF view;
	ASwapchainContext::updateViewForExtent(view, extent);
	view.setClippingPlanes(1.0f, 4000.0f);

	swapchainContext->setView(0, view);
	return swapchainContext;
}

VkSurfaceKHR
	evan::AndroidSurfacePlatform::createSurface(VkInstance instance) const
{
	if (_window == nullptr) {
		throw std::runtime_error("AndroidSurfacePlatform has no native window");
	}

	this->getLogger().info()
		<< "Creating Vulkan surface for AndroidSurfacePlatform";

	VkAndroidSurfaceCreateInfoKHR createInfo {};
	createInfo.sType  = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
	createInfo.window = _window;
	createInfo.flags  = 0;
	createInfo.pNext  = nullptr;

	VkSurfaceKHR surface = VK_NULL_HANDLE;
	if (vkCreateAndroidSurfaceKHR(instance, &createInfo, nullptr, &surface)
		!= VK_SUCCESS) {
		throw std::runtime_error("Failed to create Android Vulkan surface");
	}
	this->getLogger().info() << "Vulkan surface created successfully";
	return surface;
}

VkExtent2D evan::AndroidSurfacePlatform::getFramebufferExtent() const
{
	if (_window == nullptr) {
		return { 0, 0 };
	}

	const int32_t width	 = ANativeWindow_getWidth(_window);
	const int32_t height = ANativeWindow_getHeight(_window);
	return { static_cast<uint32_t>(width > 0 ? width : 0),
			 static_cast<uint32_t>(height > 0 ? height : 0) };
}

///////////////////////
// Protected Methods //
///////////////////////

std::filesystem::path evan::AndroidSurfacePlatform::getDefaultCacheRoot() const
{
	return _cacheRoot;
}
