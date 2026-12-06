/*
** ETIB PROJECT, 2026
** xider
** File description:
** RessourceManager
*/

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include <utility/ressource_provider.hpp>
#include <utility/graphic/material.hpp>
#include <utility/graphic/texture.hpp>

#include <utility/logging/loggable.hpp>
#include <utility/logging/default_logger.hpp>

#include "GPUMaterial.hpp"
#include "GPUTexture.hpp"
#include "GPUShader.hpp"

namespace evan
{
	/**
	 * @brief The RessourceManager class is responsible for managing GPU
	 * resources such as materials and textures.
	 *
	 * The RessourceManager interacts with the utility::RessourceProvider to
	 * load materials and textures, and it creates corresponding GPU resources
	 * (GPUMaterial and GPUTexture) for use in rendering. It maintains internal
	 * maps to store these GPU resources for efficient retrieval based on their
	 * IDs.
	 */
	class RessourceManager:
		protected utility::logging::Loggable<RessourceManager,
											 utility::logging::DefaultLogger>
	{
		public:
		/**
		 * @brief Constructs a RessourceManager instance with the given resource
		 * provider, device context, and renderer.
		 *
		 * @param ressourceProvider A shared pointer to a
		 * utility::RessourceProvider instance used to load materials and
		 * textures.
		 * @param deviceContext A shared pointer to a DeviceContext instance
		 * used to create GPU resources.
		 *
		 * @note The constructor initializes the resource manager and
		 * synchronizes the GPU resources with the loaded materials and textures
		 * from the resource provider.
		 */
		RessourceManager(
			std::shared_ptr<utility::RessourceProvider> ressourceProvider,
			std::shared_ptr<DeviceContext> deviceContext);

		/**
		 * @brief Destructs the RessourceManager instance and cleans up GPU
		 * resources.
		 */
		~RessourceManager();

		/**
		 * @brief Initializes the RessourceManager by synchronizing GPU
		 * resources with the materials and textures loaded from the resource
		 * provider.
		 *
		 * This method should be called after constructing the RessourceManager
		 * to ensure that all GPU resources are properly initialized and
		 * synchronized with the loaded materials and textures. It may also be
		 * called to refresh the GPU resources if there are changes in the
		 * loaded materials or textures.
		 *
		 * @param renderer A shared pointer to the Renderer instance that may be
		 * used for resource initialization and management during the
		 * synchronization process. This allows the RessourceManager to interact
		 * with the Renderer as needed to ensure that GPU resources are properly
		 * set up for rendering operations.
		 */
		void init(std::shared_ptr<Renderer> renderer);

		/**
		 * @brief Synchronizes the GPU resources with the materials and textures
		 * loaded from the resource provider.
		 *
		 * This method checks the materials and textures loaded in the resource
		 * provider and creates corresponding GPU resources for any new
		 * materials or textures that have been added since the last
		 * synchronization. If the `refresh` parameter is set to true, it will
		 * also destroy and recreate GPU resources for materials and textures
		 * that have been modified.
		 *
		 * @param refresh A boolean flag indicating whether to refresh existing
		 * GPU resources for modified materials and textures. Default is false.
		 *
		 * @note This method should be called whenever there are changes in the
		 * loaded materials or textures to ensure that the GPU resources are up
		 * to date.
		 *
		 * @note This method binds const references to the provider's live maps.
		 * It must run on the same thread as, and never interleaved with, any
		 * provider mutation (e.g. font-atlas generation), otherwise iteration
		 * would race with map reallocation.
		 */
		void sync(bool refresh = false);

		/**
		 * @brief Creates, or returns, a material bound to a specific shader.
		 *
		 * The variant shares @p sourceMaterialID's CPU-side textures and alpha
		 * mode but records its draws with the pipeline of @p shaderName. It is
		 * the mechanism behind the per-mesh shader selection of
		 * Engine::addMesh, and lets a workload render one surface through
		 * several pipelines (shader permutations, benchmarks).
		 *
		 * Variants are cached per (source material, shader) pair, so repeated
		 * calls return the same id and do not allocate another GPU material.
		 * Variant ids are allocated above the provider's id range, so they
		 * never collide with a provider material.
		 *
		 * @param sourceMaterialID Material id in the resource provider.
		 * @param shaderName Shader name resolvable by the provider (see
		 * utility::RessourceProvider::getShaderID).
		 * @return The variant material id, or 0 when the renderer is not bound
		 * yet, or the source material or the shader does not exist.
		 */
		uint32_t createMaterialVariant(uint32_t sourceMaterialID,
									   const std::string &shaderName);

		/**
		 * @brief Creates a material from an already-uploaded texture.
		 *
		 * Used to bind a render target color image as a material texture: the
		 * caller passes a GPUTexture that wraps (without owning) the target
		 * image, and the material is registered under a new id above the
		 * provider material range.
		 *
		 * @param shaderName Shader resolvable by the provider.
		 * @param texture The texture bound as the material's albedo slot.
		 * @param alphaMode The alpha semantics used to pick the pipeline.
		 * @return The material id, or 0 when the shader is unknown or the
		 * renderer has not been initialized.
		 */
		uint32_t
			createMaterialFromTexture(const std::string &shaderName,
									  std::shared_ptr<GPUTexture> texture,
									  utility::graphic::AlphaMode alphaMode =
										  utility::graphic::AlphaMode::Opaque);

		/**
		 * @brief Releases every cached GPU wrapper owned by this manager.
		 *
		 * Clears the material, texture and shader caches. With the wrappers
		 * being RAII, dropping them destroys their Vulkan resources. Call this
		 * explicitly before tearing down the Renderer's descriptor pool so that
		 * descriptor sets are freed while the pool is still valid.
		 */
		void cleanup();

		/**
		 * @brief Retrieves a shared pointer to the GPUMaterial associated with
		 * the given material ID.
		 *
		 * @param id The unique identifier for the material resource.
		 *
		 * @return A shared pointer to the corresponding GPUMaterial if found,
		 * or nullptr if not found.
		 */
		std::shared_ptr<GPUMaterial> getMaterial(uint32_t id) const;

		/**
		 * @brief Retrieves a shared pointer to the GPUTexture associated with
		 * the given texture ID.
		 *
		 * @param id The unique identifier for the texture resource.
		 *
		 * @return A shared pointer to the corresponding GPUTexture if found, or
		 * nullptr if not found.
		 */
		std::shared_ptr<GPUTexture> getTexture(uint32_t id) const;

		/**
		 * @brief Retrieves a shared pointer to the GPUShader associated with
		 * the given shader ID.
		 *
		 * @param id The unique identifier for the shader resource.
		 *
		 * @return A shared pointer to the corresponding GPUShader if found, or
		 * nullptr if not found.
		 */
		std::shared_ptr<GPUShader> getShader(uint32_t id) const;

		/**
		 * @brief Counter that changes whenever cached material state may
		 * have changed.
		 *
		 * Resolving a material for recording means a hash lookup for the
		 * material, the shader, the pipeline and the pipeline layout, plus
		 * reading the descriptor sets of the current frame slot. The renderer
		 * caches that state per material id, so it needs a cheap way to know
		 * when the cache went stale: this counter moves on every
		 * synchronization pass that actually rebuilt or updated a material,
		 * on every material variant creation and on cleanup(). A skipped
		 * synchronization (the version short-circuit) leaves it untouched, so
		 * a cache can outlive a frame and is only rebuilt when it must be.
		 *
		 * @return The current material generation.
		 */
		[[nodiscard]] uint64_t getMaterialGeneration() const noexcept;

		/**
		 * @brief Retrieves the map of all GPUShaders managed by the
		 * RessourceManager.
		 *
		 * @return A const reference to the unordered map where the key is the
		 * unique shader ID and the value is a shared pointer to the
		 * corresponding GPUShader.
		 */
		[[nodiscard]] const std::unordered_map<uint32_t,
											   std::shared_ptr<GPUShader>> &
			getShaders() const;

		protected:
		/**
		 * @brief Internal method to retrieve the next unique ID for a resource.
		 *
		 * This method can be used to generate unique IDs for GPU resources
		 * based on the materials and textures loaded from the resource
		 * provider.
		 */
		std::shared_ptr<utility::RessourceProvider> _ressourceProvider;

		/**
		 * @brief Shared pointer to the DeviceContext used for creating GPU
		 * resources.
		 *
		 * This member variable holds a shared pointer to the DeviceContext
		 * instance, which provides access to Vulkan device resources and
		 * configurations needed for creating GPU materials and textures. It is
		 * used throughout the RessourceManager to ensure that GPU resources are
		 * created with the correct device context.
		 */
		std::shared_ptr<DeviceContext> _deviceContext;

		/**
		 * @brief Weak pointer to the Renderer instance.
		 *
		 * A weak pointer is used to avoid a reference cycle between the
		 * Renderer (which owns this manager) and this manager (which used to
		 * own the Renderer). Lock it where the Renderer is needed.
		 */
		std::weak_ptr<Renderer> _renderer;

		/**
		 * @brief Internal maps to store GPU materials and textures for
		 * efficient retrieval based on their unique IDs.
		 */
		std::unordered_map<uint32_t, std::shared_ptr<GPUMaterial>> _materials;

		/**
		 * @brief Internal map to store GPU textures for efficient
		 * retrieval based on their unique IDs.
		 */
		std::unordered_map<uint32_t, std::shared_ptr<GPUTexture>> _textures;

		/**
		 * @brief Internal map to store GPU shaders for efficient
		 * retrieval based on their unique IDs.
		 */
		std::unordered_map<uint32_t, std::shared_ptr<GPUShader>> _shaders;

		/**
		 * @brief Version of the provider at the last full synchronization pass.
		 *
		 * Snapshot taken before the pass and stored after it, so a mutation
		 * occurring mid-pass stays unseen and triggers another pass next sync.
		 */
		uint64_t _syncedVersion = 0;

		/**
		 * @brief Generation of the cached material state, see
		 * getMaterialGeneration().
		 */
		uint64_t _materialGeneration = 0;

		/**
		 * @brief Whether at least one full synchronization pass has completed.
		 *
		 * Prevents the first sync() from being skipped: the provider starts at
		 * version 0, so a bare version comparison would treat it as "already
		 * synchronized".
		 */
		bool _synchronized = false;

		/**
		 * @brief First id handed out to a material variant.
		 *
		 * Provider ids are small sequential counters, so the high half of the
		 * id space is reserved for variants; createMaterialVariant() still
		 * skips an id that is already taken.
		 */
		static constexpr uint32_t kFirstMaterialVariantID = 0x80000000u;

		/**
		 * @brief Cache of the variants created by createMaterialVariant().
		 *
		 * The key packs the source material id in the high 32 bits and the
		 * shader id in the low 32 bits.
		 */
		std::unordered_map<uint64_t, uint32_t> _materialVariants;

		/**
		 * @brief Next candidate id for a material variant.
		 */
		uint32_t _nextMaterialVariantID = kFirstMaterialVariantID;
	};
}	 // namespace evan
