/*
** ETIB PROJECT, 2026
** evan
** File description:
** RenderTarget
*/

#include "evan/RenderTarget.hpp"

#include <utility>

evan::RenderTarget::RenderTarget(std::shared_ptr<DeviceContext> deviceContext,
								 VkFormat depthFormat, VkExtent2D extent,
								 GPUTexture::TextureType textureType)
	: _deviceContext(std::move(deviceContext))
	, _depthFormat(depthFormat)
{
	this->getLogger().info() << "Creating RenderTarget...";

	if (!_deviceContext || !_deviceContext->getDeviceBackend()) {
		this->getLogger().error()
			<< "Cannot create a render target without a device context.";
		return;
	}

	auto physicalDevice =
		_deviceContext->getDeviceBackend()->getPhysicalDevice();
	if (physicalDevice != VK_NULL_HANDLE) {
		VkPhysicalDeviceProperties properties {};
		vkGetPhysicalDeviceProperties(physicalDevice, &properties);
		_extent = clampRenderTargetExtent(
			extent,
			VkExtent2D { properties.limits.maxFramebufferWidth,
						 properties.limits.maxFramebufferHeight });
	} else {
		_extent = clampRenderTargetExtent(extent, extent);
	}

	if (!createImages() || !createImageViews() || !createRenderPass()
		|| !createFramebuffer() || !createSampler() || !createSyncResources()) {
		this->getLogger().error() << "Failed to create the render target.";
		return;
	}

	_texture = std::make_shared<GPUTexture>(_deviceContext, textureType,
											_colorView, _sampler);

	this->getLogger().info() << "RenderTarget created at " << _extent.width
							 << "x" << _extent.height << ".";
}

evan::RenderTarget::~RenderTarget()
{
	this->destroy(_deviceContext && _deviceContext->getDeviceBackend()
					  ? _deviceContext->getDeviceBackend()->getDevice()
					  : VK_NULL_HANDLE);
}

void evan::RenderTarget::destroy(VkDevice device)
{
	_texture.reset();

	if (device == VK_NULL_HANDLE) {
		return;
	}

	if (_fence != VK_NULL_HANDLE) {
		vkDestroyFence(device, _fence, nullptr);
		_fence = VK_NULL_HANDLE;
	}
	if (_commandBuffer != VK_NULL_HANDLE && _deviceContext) {
		vkFreeCommandBuffers(device, _deviceContext->getCommandPool(), 1,
							 &_commandBuffer);
		_commandBuffer = VK_NULL_HANDLE;
	}
	if (_sampler != VK_NULL_HANDLE) {
		vkDestroySampler(device, _sampler, nullptr);
		_sampler = VK_NULL_HANDLE;
	}
	if (_framebuffer != VK_NULL_HANDLE) {
		vkDestroyFramebuffer(device, _framebuffer, nullptr);
		_framebuffer = VK_NULL_HANDLE;
	}
	if (_renderPass != VK_NULL_HANDLE) {
		vkDestroyRenderPass(device, _renderPass, nullptr);
		_renderPass = VK_NULL_HANDLE;
	}
	if (_depthView != VK_NULL_HANDLE) {
		vkDestroyImageView(device, _depthView, nullptr);
		_depthView = VK_NULL_HANDLE;
	}
	if (_colorView != VK_NULL_HANDLE) {
		vkDestroyImageView(device, _colorView, nullptr);
		_colorView = VK_NULL_HANDLE;
	}
	if (_depthImage != VK_NULL_HANDLE) {
		vkDestroyImage(device, _depthImage, nullptr);
		_depthImage = VK_NULL_HANDLE;
	}
	if (_depthMemory != VK_NULL_HANDLE) {
		vkFreeMemory(device, _depthMemory, nullptr);
		_depthMemory = VK_NULL_HANDLE;
	}
	if (_colorImage != VK_NULL_HANDLE) {
		vkDestroyImage(device, _colorImage, nullptr);
		_colorImage = VK_NULL_HANDLE;
	}
	if (_colorMemory != VK_NULL_HANDLE) {
		vkFreeMemory(device, _colorMemory, nullptr);
		_colorMemory = VK_NULL_HANDLE;
	}
}

void evan::RenderTarget::resetCommandBuffer()
{
	if (_commandBuffer == VK_NULL_HANDLE) {
		return;
	}
	vkResetCommandBuffer(_commandBuffer, 0);
}

VkRenderPass evan::RenderTarget::createRenderPassHandle(VkDevice device,
														VkFormat colorFormat,
														VkFormat depthFormat)
{
	VkAttachmentDescription colorAttachment {};
	colorAttachment.format		   = colorFormat;
	colorAttachment.samples		   = VK_SAMPLE_COUNT_1_BIT;
	colorAttachment.loadOp		   = VK_ATTACHMENT_LOAD_OP_CLEAR;
	colorAttachment.storeOp		   = VK_ATTACHMENT_STORE_OP_STORE;
	colorAttachment.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	colorAttachment.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
	// The pass hands the image back ready to be sampled by a material.
	colorAttachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

	VkAttachmentDescription depthAttachment {};
	depthAttachment.format		   = depthFormat;
	depthAttachment.samples		   = VK_SAMPLE_COUNT_1_BIT;
	depthAttachment.loadOp		   = VK_ATTACHMENT_LOAD_OP_CLEAR;
	depthAttachment.storeOp		   = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	depthAttachment.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	depthAttachment.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
	depthAttachment.finalLayout =
		VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

	VkAttachmentReference colorReference {};
	colorReference.attachment = 0;
	colorReference.layout	  = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

	VkAttachmentReference depthReference {};
	depthReference.attachment = 1;
	depthReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

	VkSubpassDescription subpass {};
	subpass.pipelineBindPoint		= VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount	= 1;
	subpass.pColorAttachments		= &colorReference;
	subpass.pDepthStencilAttachment = &depthReference;

	// The entry dependency orders the clear against earlier writes, and the
	// exit dependency makes the final layout transition visible to the
	// fragment shaders that sample the image afterwards.
	VkSubpassDependency dependencies[2] {};
	dependencies[0].srcSubpass	 = VK_SUBPASS_EXTERNAL;
	dependencies[0].dstSubpass	 = 0;
	dependencies[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
		| VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
	dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
		| VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
	dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
		| VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

	dependencies[1].srcSubpass = 0;
	dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
	dependencies[1].srcStageMask =
		VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	dependencies[1].dstStageMask  = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

	const VkAttachmentDescription attachments[2] = { colorAttachment,
													 depthAttachment };

	VkRenderPassCreateInfo renderPassInfo {};
	renderPassInfo.sType		   = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	renderPassInfo.attachmentCount = 2;
	renderPassInfo.pAttachments	   = attachments;
	renderPassInfo.subpassCount	   = 1;
	renderPassInfo.pSubpasses	   = &subpass;
	renderPassInfo.dependencyCount = 2;
	renderPassInfo.pDependencies   = dependencies;

	VkRenderPass renderPass = VK_NULL_HANDLE;
	if (vkCreateRenderPass(device, &renderPassInfo, nullptr, &renderPass)
		!= VK_SUCCESS) {
		return VK_NULL_HANDLE;
	}
	return renderPass;
}

/////////////////////
// Private methods //
/////////////////////

bool evan::RenderTarget::createImages()
{
	auto deviceBackend = _deviceContext->getDeviceBackend();

	ADeviceBackend::CreateImageProperties colorProperties = {
		._width		 = _extent.width,
		._height	 = _extent.height,
		._mipLevels	 = 1,
		._numSamples = VK_SAMPLE_COUNT_1_BIT,
		._format	 = kColorFormat,
		._tiling	 = VK_IMAGE_TILING_OPTIMAL,
		._usage =
			VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		._properties  = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
		._image		  = _colorImage,
		._imageMemory = _colorMemory
	};
	if (deviceBackend->createImage(colorProperties) != Error::Ok) {
		this->getLogger().error() << "Failed to create the render target color "
									 "image.";
		return false;
	}

	ADeviceBackend::CreateImageProperties depthProperties = {
		._width		  = _extent.width,
		._height	  = _extent.height,
		._mipLevels	  = 1,
		._numSamples  = VK_SAMPLE_COUNT_1_BIT,
		._format	  = _depthFormat,
		._tiling	  = VK_IMAGE_TILING_OPTIMAL,
		._usage		  = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
		._properties  = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
		._image		  = _depthImage,
		._imageMemory = _depthMemory
	};
	if (deviceBackend->createImage(depthProperties) != Error::Ok) {
		this->getLogger().error() << "Failed to create the render target depth "
									 "image.";
		return false;
	}

	return initializeColorLayout();
}

bool evan::RenderTarget::initializeColorLayout()
{
	auto deviceBackend = _deviceContext->getDeviceBackend();
	auto commandPool   = _deviceContext->getCommandPool();

	VkCommandBuffer commandBuffer =
		deviceBackend->beginSingleTimeCommands(commandPool);

	VkImageMemoryBarrier barrier {};
	barrier.sType				= VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.oldLayout			= VK_IMAGE_LAYOUT_UNDEFINED;
	barrier.newLayout			= VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image				= _colorImage;
	barrier.subresourceRange.aspectMask		= VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.baseMipLevel	= 0;
	barrier.subresourceRange.levelCount		= 1;
	barrier.subresourceRange.baseArrayLayer = 0;
	barrier.subresourceRange.layerCount		= 1;
	barrier.srcAccessMask					= 0;
	barrier.dstAccessMask					= VK_ACCESS_SHADER_READ_BIT;

	vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
						 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr,
						 0, nullptr, 1, &barrier);

	deviceBackend->endSingleTimeCommands(
		commandPool, _deviceContext->getGraphicsQueue(), commandBuffer);
	return true;
}

bool evan::RenderTarget::createImageViews()
{
	auto deviceBackend = _deviceContext->getDeviceBackend();

	const auto colorView = deviceBackend->createImageView(
		_colorImage, kColorFormat, VK_IMAGE_ASPECT_COLOR_BIT, 1);
	if (colorView.code != Error::Ok) {
		this->getLogger().error()
			<< "Failed to create the render target color image view.";
		return false;
	}
	_colorView = colorView.value;

	const auto depthView = deviceBackend->createImageView(
		_depthImage, _depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT, 1);
	if (depthView.code != Error::Ok) {
		this->getLogger().error()
			<< "Failed to create the render target depth image view.";
		return false;
	}
	_depthView = depthView.value;
	return true;
}

bool evan::RenderTarget::createRenderPass()
{
	_renderPass =
		createRenderPassHandle(_deviceContext->getDeviceBackend()->getDevice(),
							   kColorFormat, _depthFormat);
	if (_renderPass == VK_NULL_HANDLE) {
		this->getLogger().error()
			<< "Failed to create the render target render pass.";
		return false;
	}
	return true;
}

bool evan::RenderTarget::createFramebuffer()
{
	const VkImageView attachments[2] = { _colorView, _depthView };

	VkFramebufferCreateInfo framebufferInfo {};
	framebufferInfo.sType			= VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	framebufferInfo.renderPass		= _renderPass;
	framebufferInfo.attachmentCount = 2;
	framebufferInfo.pAttachments	= attachments;
	framebufferInfo.width			= _extent.width;
	framebufferInfo.height			= _extent.height;
	framebufferInfo.layers			= 1;

	if (vkCreateFramebuffer(_deviceContext->getDeviceBackend()->getDevice(),
							&framebufferInfo, nullptr, &_framebuffer)
		!= VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to create the render target framebuffer.";
		return false;
	}
	return true;
}

bool evan::RenderTarget::createSampler()
{
	VkSamplerCreateInfo samplerInfo {};
	samplerInfo.sType			 = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter		 = VK_FILTER_LINEAR;
	samplerInfo.minFilter		 = VK_FILTER_LINEAR;
	samplerInfo.mipmapMode		 = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	samplerInfo.addressModeU	 = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeV	 = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeW	 = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.anisotropyEnable = VK_FALSE;
	samplerInfo.compareEnable	 = VK_FALSE;
	samplerInfo.compareOp		 = VK_COMPARE_OP_ALWAYS;
	samplerInfo.minLod			 = 0.0f;
	samplerInfo.maxLod			 = 0.0f;

	if (vkCreateSampler(_deviceContext->getDeviceBackend()->getDevice(),
						&samplerInfo, nullptr, &_sampler)
		!= VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to create the render target sampler.";
		return false;
	}
	return true;
}

bool evan::RenderTarget::createSyncResources()
{
	VkDevice device = _deviceContext->getDeviceBackend()->getDevice();

	VkCommandBufferAllocateInfo allocInfo {};
	allocInfo.sType		  = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocInfo.commandPool = _deviceContext->getCommandPool();
	allocInfo.level		  = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocInfo.commandBufferCount = 1;

	if (vkAllocateCommandBuffers(device, &allocInfo, &_commandBuffer)
		!= VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to allocate the render target command buffer.";
		return false;
	}

	VkFenceCreateInfo fenceInfo {};
	fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

	if (vkCreateFence(device, &fenceInfo, nullptr, &_fence) != VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to create the render target fence.";
		return false;
	}
	return true;
}
