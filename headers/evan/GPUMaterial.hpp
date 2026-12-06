/*
** ETIB PROJECT, 2026
** evan
** File description:
** GPUMaterial
*/

#pragma once

#include "evan/EvanPlatform.hpp"

#include <utility/graphic/material.hpp>

#include <utility/logging/loggable.hpp>
#include <utility/logging/default_logger.hpp>

#include "evan/ADeviceBackend.hpp"
#include "evan/DeviceContext.hpp"
#include "evan/RenderSettings.hpp"

#include "GPUTexture.hpp"

namespace evan
{
	class Renderer;

	/**
	 * @class GPUMaterial
	 *
	 * @brief Represents a material in the rendering engine, encapsulating
	 * texture data, image views, samplers, and descriptor sets for use in
	 * Vulkan rendering operations.
	 *
	 * The GPUMaterial class is responsible for managing the Vulkan resources
	 * associated with a material, including creating images from texture files,
	 * generating mipmaps, creating image views and samplers, and setting up
	 * descriptor sets for shader access. It provides methods for initializing
	 * these resources based on a given texture path and the device context and
	 * renderer instances. The class also includes functionality for cleaning up
	 * Vulkan resources when they are no longer needed.
	 */
	class GPUMaterial:
		protected utility::logging::Loggable<GPUMaterial,
											 utility::logging::DefaultLogger>
	{
		public:
		/**
		 * @brief Constructs a GPUMaterial instance using the provided device
		 * context, renderer, and texture path.
		 *
		 * This constructor initializes the material by creating a Vulkan image
		 * from the specified texture file, generating mipmaps for the image,
		 * creating an image view and sampler, and setting up descriptor sets
		 * for shader access. It utilizes the provided device context and
		 * renderer to access necessary Vulkan resources and configurations for
		 * these operations.
		 *
		 * @param deviceContext A reference to the DeviceContext instance, which
		 * provides access to Vulkan device resources and configurations needed
		 * for creating images, image views, samplers, and descriptor sets.
		 * @param renderer A reference to the Renderer instance, which may be
		 * used to access rendering configurations or resources needed for
		 * material initialization.
		 * @param material A reference to the utility::graphic::Material
		 * instance, which contains information about the material's shader and
		 * textures, used to initialize the Vulkan resources for this material.
		 * @param shaderID The unique ID of the shader associated with this
		 * material, used to identify which shader program should be used when
		 * rendering objects that utilize this material.
		 *
		 * @note The constructor performs several Vulkan operations, including:
		 * - Creating a Vulkan image from the specified texture file.
		 * - Generating mipmaps for the created image.
		 * - Creating an image view for the Vulkan image.
		 * - Creating a sampler for the Vulkan image.
		 * - Setting up descriptor sets for shader access to the material's
		 * texture data.
		 */
		GPUMaterial(std::shared_ptr<DeviceContext> deviceContext,
					const Renderer &renderer,
					const utility::graphic::Material &material,
					uint32_t shaderID);

		/**
		 * @brief Constructs a material from already-uploaded textures.
		 *
		 * This is the path used for render targets: the caller owns the
		 * textures (or wraps a target's image) and only needs the descriptor
		 * sets that bind them with @p shaderID.
		 *
		 * @param deviceContext The device owning the descriptor sets.
		 * @param renderer The renderer providing the descriptor layout, pool
		 * and uniform buffers.
		 * @param shaderID The shader the material draws with.
		 * @param textures The textures bound to the material bindings.
		 * @param alphaMode The alpha semantics used for pipeline selection.
		 */
		GPUMaterial(std::shared_ptr<DeviceContext> deviceContext,
					const Renderer &renderer, uint32_t shaderID,
					std::vector<std::shared_ptr<GPUTexture>> textures,
					utility::graphic::AlphaMode alphaMode =
						utility::graphic::AlphaMode::Opaque);

		~GPUMaterial();

		/**
		 * @brief Destroys the Vulkan resources associated with the material.
		 *
		 * This method cleans up all Vulkan resources allocated for the
		 * material, including the Vulkan image, image view, sampler, and
		 * descriptor sets. It should be called when the material is no longer
		 * needed to free up GPU resources and prevent memory leaks.
		 *
		 * @param device The Vulkan logical device used to destroy the
		 * associated resources. This device should be the same one used to
		 * create the resources in the first place.
		 *
		 * @note The method performs several Vulkan cleanup operations,
		 * including:
		 * - Destroying the Vulkan image associated with the material.
		 * - Freeing the memory allocated for the Vulkan image.
		 * - Destroying the image view associated with the Vulkan image.
		 * - Destroying the sampler associated with the material.
		 * - Cleaning up any descriptor sets associated with the material.
		 */
		void destroy(VkDevice device);

		/**
		 * @brief Updates the GPUMaterial with new texture data and resources.
		 *
		 * This method updates the GPUMaterial by reinitializing its Vulkan
		 * resources based on the provided material's texture data.
		 * It creates new Vulkan images, image views, samplers,
		 * and descriptor sets as needed to reflect any changes in the
		 * material's properties or associated textures.
		 *
		 * @param deviceContext A shared pointer to the DeviceContext instance,
		 * which provides access to Vulkan device resources and configurations
		 * needed for updating images, image views, samplers, and descriptor
		 * sets.
		 * @param renderer A reference to the Renderer instance, which may be
		 * used to access rendering configurations or resources needed for
		 * material updates. The previous descriptor sets and textures are
		 * handed to its deferred deletion queue, so they are only released
		 * once the frames that may still reference them have completed.
		 * @param material A reference to the utility::graphic::Material
		 * instance, which contains updated information about the material's
		 * shader and textures, used to reinitialize the Vulkan resources for
		 * this material.
		 * @param shaderID The unique ID of the shader associated with this
		 * material, used to identify which shader program should be used when
		 * rendering objects that utilize this material.
		 */
		void update(std::shared_ptr<DeviceContext> deviceContext,
					const Renderer &renderer,
					const utility::graphic::Material &material,
					uint32_t shaderID);

		/**
		 * @brief Retrieves the Vulkan descriptor sets associated with this
		 * material.
		 *
		 * This method returns a vector of Vulkan descriptor sets that have been
		 * created for this material. These descriptor sets can be used in
		 * shader programs to access the material's texture data and other
		 * associated resources during rendering operations.
		 *
		 * @return A const reference to the vector of VkDescriptorSet objects
		 * representing the descriptor sets associated with this material. These
		 * descriptor sets can be bound to shader stages to provide access to
		 * the material's resources during rendering.
		 *
		 * @note The returned reference is invalidated when the descriptor sets
		 * are rebuilt (`createDescriptorSets`, `update`) or when the material
		 * is destroyed. Callers must not hold it beyond the current bind.
		 */
		const std::vector<VkDescriptorSet> &getDescriptorSets() const;

		/**
		 * @brief Retrieves the unique shader ID associated with this material.
		 *
		 * This method returns the unique ID of the shader that is associated
		 * with this material. The shader ID is used to identify which shader
		 * program should be used when rendering objects that utilize this
		 * material, allowing for proper rendering of the material's visual
		 * properties based on the shader's functionality and characteristics.
		 *
		 * @return uint32_t The unique shader ID associated with this material,
		 * used to identify the shader program for rendering objects that use
		 * this material.
		 */
		uint32_t getShaderID() const;

		/**
		 * @brief Retrieves the blend mode this material has to be drawn with.
		 *
		 * Derived from the alpha semantics declared by the material (see
		 * utility::graphic::Material::getAlphaMode). AlphaMode::Mask is
		 * projected onto the alpha pipeline for now: a masked texel whose alpha
		 * is close to zero contributes nothing once blended, which keeps
		 * alpha-tested content visually correct until shaders can discard below
		 * the cutoff.
		 *
		 * @return BlendMode::Alpha for Mask and Blend materials,
		 * BlendMode::Opaque otherwise.
		 */
		[[nodiscard]] BlendMode getBlendMode() const;

		/**
		 * @brief Retrieves the version number of the uploaded material.
		 *
		 * This method returns the version number of the material that was
		 * uploaded to the GPU. This is useful for tracking changes and updates
		 * to the material's properties and resources.
		 *
		 * @return uint32_t The version number of the uploaded material.
		 */
		uint32_t getUploadedVersion() const;

		protected:
		/**
		 * @brief Creates Vulkan descriptor sets for the material, allowing
		 * shaders to access the material's texture data and associated
		 * resources during rendering operations.
		 *
		 * This method sets up descriptor sets for the material, which can be
		 * bound to shader stages to provide access to the material's Vulkan
		 * image, image view, sampler, and other associated resources. The
		 * descriptor sets are configured based on the provided descriptor set
		 * layout and uniform buffers.
		 *
		 * @param logicalDevice The Vulkan logical device used to create the
		 * descriptor sets. This device should be the same one used to create
		 * the material's Vulkan resources.
		 * @param descriptorSetLayout The Vulkan descriptor set layout that
		 * defines the structure of the descriptor sets to be created for this
		 * material. The layout should match the expected bindings in the shader
		 * programs that will access the material's resources.
		 * @param descriptorPool The Vulkan descriptor pool from which the
		 * descriptor sets will be allocated. This pool should have sufficient
		 * capacity to allocate the required number of descriptor sets for this
		 * material.
		 * @param uniformBuffers A vector of Vulkan buffer handles representing
		 * uniform buffers that may be used in the descriptor sets for shader
		 * access to uniform data associated with the material.
		 *
		 * @note The method performs several Vulkan operations, including:
		 * - Allocating descriptor sets from the specified descriptor pool based
		 * on the provided descriptor set layout.
		 * - Configuring the allocated descriptor sets with the material's
		 * Vulkan image, image view, sampler, and any provided uniform buffers
		 * according to the expected bindings in the shader programs.
		 * - Storing the created descriptor sets for use in shader access and
		 * rendering operations.
		 */
		void createDescriptorSets(VkDevice logicalDevice,
								  VkDescriptorSetLayout descriptorSetLayout,
								  VkDescriptorPool descriptorPool,
								  const std::vector<VkBuffer> &uniformBuffers);

		/**
		 * @brief Releases every Vulkan resource owned by this material.
		 *
		 * Descriptor sets are freed before the textures they reference are
		 * destroyed. This method is idempotent, so it is safe to call from both
		 * the destructor and the public destroy() method.
		 */
		void cleanup();

		/**
		 * @brief Frees the descriptor sets allocated for this material and
		 * clears the container.
		 *
		 * @param device The Vulkan logical device used to free the descriptor
		 * sets. When VK_NULL_HANDLE or when no descriptor sets are present,
		 * this method only clears the container.
		 */
		void freeDescriptorSets(VkDevice device);

		/**
		 * Textures associated with the material, categorized by their intended
		 * use in the rendering pipeline.
		 */
		std::vector<std::shared_ptr<GPUTexture>> _textures;

		/**
		 * The unique ID associated with the shader used by this material.
		 */
		uint32_t _shaderID;

		/**
		 * The alpha semantics declared by the material this object uploads.
		 *
		 * Kept so the renderer can pick the opaque or the alpha-blended
		 * pipeline variant without reaching back into the CPU-side material.
		 */
		utility::graphic::AlphaMode _alphaMode =
			utility::graphic::AlphaMode::Opaque;

		/**
		 * Vector of Vulkan descriptor sets associated with the material.
		 */
		std::vector<VkDescriptorSet> _descriptorSets;

		/**
		 * The Vulkan descriptor pool from which the descriptor sets were
		 * allocated. Stored so they can be freed when the material is
		 * destroyed.
		 */
		VkDescriptorPool _descriptorPool = VK_NULL_HANDLE;

		/**
		 * The version number of the material, used for tracking changes and
		 * updates to the material's properties and resources.
		 */
		uint32_t _uploadedVersion = 0;

		/**
		 * The device context used to create this material, kept alive for the
		 * lifetime of the material so that cleanup can safely destroy its
		 * Vulkan resources.
		 */
		std::shared_ptr<DeviceContext> _deviceContext;

		private:
		uint32_t getBinding(GPUTexture::TextureType type);
	};
}	 // namespace evan
