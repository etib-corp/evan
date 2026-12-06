/*
** ETIB PROJECT, 2026
** evan
** File description:
** RenderTarget
*/

#pragma once

#include "evan/EvanPlatform.hpp"

#include "evan/DeviceContext.hpp"
#include "evan/GPUTexture.hpp"

#include <utility/logging/loggable.hpp>
#include <utility/logging/default_logger.hpp>

#include <memory>

namespace evan
{
	/**
	 * @brief An offscreen color target that can be sampled as a texture.
	 *
	 * A RenderTarget owns a single-sampled color image (COLOR_ATTACHMENT |
	 * SAMPLED), a matching depth image, the image views, a framebuffer, a
	 * render pass and a sampler. The render pass clears the color image and
	 * leaves it in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL once the pass
	 * completes, so the image can be bound as a combined image sampler by a
	 * material without an extra layout transition.
	 *
	 * The render pass is structurally identical to the canonical offscreen
	 * render pass the Renderer builds its offscreen pipelines against (same
	 * attachment formats, sample count and subpass), which is what makes the
	 * pipelines compatible with this target.
	 *
	 * @note The extent is fixed for the lifetime of the target: a target whose
	 * size changes is recreated instead. A render target is not a swapchain
	 * image, so it is rendered by Renderer::drawOffscreen() rather than by the
	 * per-frame swapchain presentation path.
	 */
	class RenderTarget:
		protected utility::logging::Loggable<RenderTarget,
											 utility::logging::DefaultLogger>
	{
		public:
		/**
		 * @brief The Vulkan format of the color image.
		 *
		 * A plain UNORM format keeps the target independent from the surface
		 * format selected by the backend and is sampleable on every device.
		 */
		static constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_UNORM;

		/**
		 * @brief Creates the render pass shared by every offscreen target.
		 *
		 * The same helper builds the render pass a target owns and the
		 * canonical one the Renderer creates pipelines against, so both are
		 * guaranteed to stay structurally compatible.
		 *
		 * @param device The Vulkan device to create the pass on.
		 * @param colorFormat The color attachment format.
		 * @param depthFormat The depth attachment format.
		 * @return The render pass handle, or VK_NULL_HANDLE on failure.
		 */
		static VkRenderPass createRenderPassHandle(VkDevice device,
												   VkFormat colorFormat,
												   VkFormat depthFormat);

		/**
		 * @brief Constructs a render target of the given extent.
		 *
		 * Creates the color and depth images, their views, the render pass and
		 * the framebuffer, plus the sampler and the synchronization objects
		 * used by Renderer::drawOffscreen(). The requested extent is clamped to
		 * the device's maximum framebuffer dimensions.
		 *
		 * Prefer Renderer::createRenderTarget(): it passes the depth format the
		 * offscreen pipelines were built with. A target built with another
		 * depth format has no compatible pipelines.
		 *
		 * @param deviceContext The device owning the Vulkan resources.
		 * @param depthFormat The depth format shared with the offscreen
		 * pipelines.
		 * @param extent The requested color image extent, in pixels.
		 * @param textureType The texture type the color image is exposed as,
		 * used by a material that samples it.
		 */
		RenderTarget(std::shared_ptr<DeviceContext> deviceContext,
					 VkFormat depthFormat, VkExtent2D extent,
					 GPUTexture::TextureType textureType =
						 GPUTexture::TextureType::Albedo);

		~RenderTarget();

		RenderTarget(const RenderTarget &)			  = delete;
		RenderTarget &operator=(const RenderTarget &) = delete;
		RenderTarget(RenderTarget &&)				  = delete;
		RenderTarget &operator=(RenderTarget &&)	  = delete;

		/**
		 * @brief Destroys every Vulkan resource owned by the target.
		 *
		 * Idempotent, so it is safe to call from the destructor as well.
		 *
		 * @param device The Vulkan device the resources were created on.
		 */
		void destroy(VkDevice device);

		/**
		 * @brief Whether every Vulkan resource was created successfully.
		 *
		 * @return True when the target can be rendered into and sampled.
		 */
		[[nodiscard]] bool isValid() const noexcept
		{
			return _renderPass != VK_NULL_HANDLE
				&& _framebuffer != VK_NULL_HANDLE
				&& _colorView != VK_NULL_HANDLE && _texture != nullptr;
		}

		/**
		 * @brief Retrieves the extent of the color image.
		 *
		 * @return The extent, in pixels.
		 */
		[[nodiscard]] VkExtent2D getExtent() const noexcept
		{
			return _extent;
		}

		/**
		 * @brief Retrieves the color image format.
		 *
		 * @return The color format.
		 */
		[[nodiscard]] VkFormat getColorFormat() const noexcept
		{
			return kColorFormat;
		}

		/**
		 * @brief Retrieves the render pass used to draw into this target.
		 *
		 * @return The render pass handle.
		 */
		[[nodiscard]] VkRenderPass getRenderPass() const noexcept
		{
			return _renderPass;
		}

		/**
		 * @brief Retrieves the framebuffer wrapping the color and depth views.
		 *
		 * @return The framebuffer handle.
		 */
		[[nodiscard]] VkFramebuffer getFramebuffer() const noexcept
		{
			return _framebuffer;
		}

		/**
		 * @brief Retrieves the color image handle.
		 *
		 * @return The color image handle.
		 */
		[[nodiscard]] VkImage getColorImage() const noexcept
		{
			return _colorImage;
		}

		/**
		 * @brief Retrieves the color image view.
		 *
		 * @return The color image view handle.
		 */
		[[nodiscard]] VkImageView getColorView() const noexcept
		{
			return _colorView;
		}

		/**
		 * @brief Retrieves the sampler used when the target is sampled.
		 *
		 * @return The sampler handle.
		 */
		[[nodiscard]] VkSampler getSampler() const noexcept
		{
			return _sampler;
		}

		/**
		 * @brief Retrieves the command buffer used to render into the target.
		 *
		 * The renderer records and submits it synchronously; it is reset
		 * before every recording.
		 *
		 * @return The command buffer handle.
		 */
		[[nodiscard]] VkCommandBuffer getCommandBuffer() const noexcept
		{
			return _commandBuffer;
		}

		/**
		 * @brief Retrieves the fence signaling that offscreen rendering is
		 * done.
		 *
		 * @return The fence handle.
		 */
		[[nodiscard]] VkFence getFence() const noexcept
		{
			return _fence;
		}

		/**
		 * @brief Retrieves the color image as a samplable texture.
		 *
		 * The returned GPUTexture does not own the image, the view or the
		 * sampler; it references the resources of this target. It can be
		 * handed to a material through
		 * RessourceManager::createMaterialFromTexture(), which is what lets a
		 * mesh display the offscreen image.
		 *
		 * @return The texture wrapper, or nullptr when the target is invalid.
		 */
		[[nodiscard]] std::shared_ptr<GPUTexture> getTexture() const
		{
			return _texture;
		}

		/**
		 * @brief Resets the render command buffer so it can be recorded again.
		 */
		void resetCommandBuffer();

		private:
		/**
		 * @brief Creates the color and depth images and their memory.
		 *
		 * @return True on success.
		 */
		bool createImages();

		/**
		 * @brief Creates the color and depth image views.
		 *
		 * @return True on success.
		 */
		bool createImageViews();

		/**
		 * @brief Moves the color image to its sampleable layout.
		 *
		 * A material may sample the target before its first offscreen render,
		 * so the layout has to be valid from creation instead of only after
		 * the first render pass.
		 *
		 * @return True on success.
		 */
		bool initializeColorLayout();

		/**
		 * @brief Creates the render pass used to draw into this target.
		 *
		 * @return True on success.
		 */
		bool createRenderPass();

		/**
		 * @brief Creates the framebuffer combining the color and depth views.
		 *
		 * @return True on success.
		 */
		bool createFramebuffer();

		/**
		 * @brief Creates the sampler used when the target is sampled.
		 *
		 * @return True on success.
		 */
		bool createSampler();

		/**
		 * @brief Creates the command buffer and the in-flight fence.
		 *
		 * @return True on success.
		 */
		bool createSyncResources();

		/**
		 * @brief The device context owning the target's resources.
		 */
		std::shared_ptr<DeviceContext> _deviceContext;

		/**
		 * @brief The depth format shared with the offscreen pipelines.
		 */
		VkFormat _depthFormat = VK_FORMAT_UNDEFINED;

		/**
		 * @brief The clamped extent of the color and depth images.
		 */
		VkExtent2D _extent = { 0, 0 };

		/**
		 * @brief The color image.
		 */
		VkImage _colorImage = VK_NULL_HANDLE;

		/**
		 * @brief The memory backing the color image.
		 */
		VkDeviceMemory _colorMemory = VK_NULL_HANDLE;

		/**
		 * @brief The color image view.
		 */
		VkImageView _colorView = VK_NULL_HANDLE;

		/**
		 * @brief The depth image.
		 */
		VkImage _depthImage = VK_NULL_HANDLE;

		/**
		 * @brief The memory backing the depth image.
		 */
		VkDeviceMemory _depthMemory = VK_NULL_HANDLE;

		/**
		 * @brief The depth image view.
		 */
		VkImageView _depthView = VK_NULL_HANDLE;

		/**
		 * @brief The render pass that clears the color image and leaves it
		 * ready for sampling.
		 */
		VkRenderPass _renderPass = VK_NULL_HANDLE;

		/**
		 * @brief The framebuffer combining the color and depth views.
		 */
		VkFramebuffer _framebuffer = VK_NULL_HANDLE;

		/**
		 * @brief The sampler used when the target is sampled.
		 */
		VkSampler _sampler = VK_NULL_HANDLE;

		/**
		 * @brief The command buffer used to render into the target.
		 */
		VkCommandBuffer _commandBuffer = VK_NULL_HANDLE;

		/**
		 * @brief The fence signaling that offscreen rendering is done.
		 */
		VkFence _fence = VK_NULL_HANDLE;

		/**
		 * @brief A non-owning texture wrapper around the color image.
		 */
		std::shared_ptr<GPUTexture> _texture;
	};
}	 // namespace evan
