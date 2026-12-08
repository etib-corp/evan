/*
** ETIB PROJECT, 2026
** evan
** File description:
** WindowSwapchainContext
*/

#include "evan/WindowSwapchainContext.hpp"

#include "evan/CheckedCast.hpp"
#include "evan/DeviceContext.hpp"

evan::WindowSwapchainContext::WindowSwapchainContext(
	const DeviceContext &deviceContext, const IWindowSurfacePlatform &platform)
	: _platform(&platform)
	, _msaaSamples(deviceContext.getMsaaSamples())
	, _lastFramebufferExtent(platform.getFramebufferExtent())
{
	this->getLogger().info() << "Initializing WindowSwapchainContext...";

	this->createRenderPass(deviceContext.getDeviceBackend(), _msaaSamples,
						   desktopColorAttachmentMode(_msaaSamples));

	this->getLogger().info()
		<< "Creating swapchain images for WindowSwapchainContext...";
	_swapchainImages.push_back(std::make_shared<WindowSwapchainImage>(
		deviceContext, _lastFramebufferExtent, _renderPass));

	_viewSet.resize(1);
}

evan::WindowSwapchainContext::~WindowSwapchainContext()
{
	this->getLogger().info() << "Destroying WindowSwapchainContext...";
}

////////////////////
// Public Methods //
////////////////////

void evan::WindowSwapchainContext::destroy(VkDevice device)
{
	this->getLogger().info() << "Destroying swapchain and associated resources "
								"for WindowSwapchainContext...";

	this->getLogger().info()
		<< "Destroying render pass for WindowSwapchainContext...";
	if (_renderPass != VK_NULL_HANDLE) {
		vkDestroyRenderPass(device, _renderPass, nullptr);
		_renderPass = VK_NULL_HANDLE;
	}

	this->getLogger().info()
		<< "Destroying swapchain images for WindowSwapchainContext...";
	for (const auto &swapchainImage: _swapchainImages) {
		this->getLogger().info() << "Destroying swapchain image and releasing "
									"associated resources...";
		swapchainImage->destroy(device);
	}
}

void evan::WindowSwapchainContext::recreateSwapchain(
	const DeviceContext &deviceContext, VkRenderPass renderpass)
{
	this->getLogger().info() << "Recreating swapchain and associated resources "
								"for WindowSwapchainContext...";

	auto device = deviceContext.getDeviceBackend()->getDevice();

	this->getLogger().info()
		<< "Waiting for the device to be idle before recreating the "
		   "swapchain...";
	vkDeviceWaitIdle(device);

	VkSwapchainKHR oldSwapchain = VK_NULL_HANDLE;
	if (!_swapchainImages.empty()) {
		oldSwapchain =
			dynamic_cast<WindowSwapchainImage *>(_swapchainImages[0].get())
				->_swapchain;
	}

	this->getLogger().info()
		<< "Creating new swapchain image with the previous swapchain as "
		   "oldSwapchain...";
	auto newSwapchainImage = std::make_shared<WindowSwapchainImage>(
		deviceContext, _platform->getFramebufferExtent(), renderpass,
		oldSwapchain);

	this->getLogger().info() << "Destroying existing swapchain images for "
								"WindowSwapchainContext...";
	for (const auto &swapchainImage: _swapchainImages) {
		this->getLogger().info() << "Destroying swapchain image and releasing "
									"associated resources...";
		swapchainImage->destroy(deviceContext.getDeviceBackend()->getDevice());
	}
	_swapchainImages.clear();
	_swapchainImages.push_back(newSwapchainImage);

	this->getLogger().info()
		<< "Updating view for the new swapchain extent while preserving the "
		   "camera transform...";
	auto view = this->getViewSet()[0].view;
	ASwapchainContext::updateViewForExtent(view,
										   newSwapchainImage->getExtent());
	this->getViewSet().setView(0, view);

	_lastFramebufferExtent = _platform->getFramebufferExtent();
}

VkResult evan::WindowSwapchainContext::aquireImage(
	uint32_t index, VkDevice device, VkSemaphore imageAvailableSemaphore,
	VkFence inFlightFence, uint32_t &imageIndex)
{
	this->getLogger().info() << "Acquiring next available image from swapchain "
								"for WindowSwapchainContext...";
	VkSwapchainKHR swapchain =
		evan::checkedCast<WindowSwapchainImage>(*_swapchainImages[index])
			._swapchain;

	this->getLogger().info()
		<< "Calling vkAcquireNextImageKHR to acquire image from swapchain...";
	return vkAcquireNextImageKHR(device, swapchain, UINT64_MAX,
								 imageAvailableSemaphore, inFlightFence,
								 &imageIndex);
}

evan::ViewSet &evan::WindowSwapchainContext::getViewSet()
{
	return _viewSet;
}

const evan::ViewSet &evan::WindowSwapchainContext::getViewSet() const
{
	return _viewSet;
}

VkSampleCountFlagBits evan::WindowSwapchainContext::getMsaaSamples() const
{
	return _msaaSamples;
}

bool evan::WindowSwapchainContext::usesImageAvailableSemaphore() const
{
	return true;
}

bool evan::WindowSwapchainContext::needsSwapchainRecreation() const
{
	if (_platform == nullptr) {
		return false;
	}

	const VkExtent2D current = _platform->getFramebufferExtent();
	if (current.width == 0 || current.height == 0) {
		return false;
	}
	return current.width != _lastFramebufferExtent.width
		|| current.height != _lastFramebufferExtent.height;
}
