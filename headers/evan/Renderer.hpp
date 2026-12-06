/*
** ETIB PROJECT, 2026
** evan
** File description:
** Renderer
*/

#pragma once

#include "evan/ADeviceBackend.hpp"
#include "evan/DeviceContext.hpp"
#include "evan/ASwapchainContext.hpp"

#include "evan/Frame.hpp"

#include "evan/FrameStats.hpp"

#include "evan/RenderSettings.hpp"
#include "evan/RessourceManager.hpp"

#include "evan/GPUShader.hpp"
#include "evan/GPUVertex.hpp"
#include "evan/GPUMesh.hpp"

#include "evan/ObjectRegistry.hpp"
#include "evan/RenderObject.hpp"

#include <utility/graphic/scissor.hpp>
#include <utility/graphic/view.hpp>

#include <utility/logging/loggable.hpp>
#include <utility/logging/default_logger.hpp>

#include <fstream>
#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace evan
{
	/**
	 * @brief Reusable per-frame scratch for the draw-list build.
	 *
	 * Defined in `Renderer.cpp`; the renderer holds it behind a pointer so
	 * the recording-time structures stay out of this public header. It keeps
	 * one draw list and one frustum list per view slot, the flattened mesh
	 * list of the current frame and the multiview view list, all reused
	 * across frames with their capacity preserved.
	 */
	struct DrawListScratch;

	class RenderTarget;

	/**
	 * @brief The Renderer class is responsible for managing the graphics
	 * pipeline, descriptor sets, and rendering frames. It interacts with the
	 * device context and swapchain context to draw the scene on the screen.
	 *
	 * The Renderer class provides methods to create the graphics pipeline,
	 * descriptor set layout, and descriptor pool. It also handles the drawing
	 * of frames by recording command buffers and updating uniform buffers with
	 * scene data. The class maintains a collection of frames for rendering and
	 * manages the current frame index for synchronization.
	 *
	 * @note The Renderer class is designed to work with Vulkan and requires a
	 * valid DeviceContext and ASwapchainContext to function properly. It
	 * encapsulates the rendering logic and resource management for a
	 * Vulkan-based rendering system.
	 */
	class Renderer:
		protected utility::logging::Loggable<Renderer,
											 utility::logging::DefaultLogger>
	{
		public:
		/**
		 * @brief Constructs a Renderer object.
		 *
		 * This constructor initializes the Renderer by creating the graphics
		 * pipeline, descriptor set layout, and descriptor pool. It takes a
		 * reference to the DeviceContext, the Vulkan render pass, and the MSAA
		 * sample count as parameters. The constructor sets up the necessary
		 * resources for rendering frames and prepares the Renderer for drawing
		 * operations.
		 *
		 * @param deviceContext A reference to the DeviceContext, which provides
		 * access to the Vulkan device and related resources.
		 * @param renderPass The Vulkan render pass that defines the structure
		 * of the rendering operations.
		 * @param msaaSamples The MSAA sample count to be used for multisample
		 * anti aliasing operations in the graphics pipeline.
		 * @param perFrameSlotCount Number of view/swapchain slots each frame
		 * allocates per-frame resources for, normally
		 * frameSlotCount(viewCount, swapchainCount). Clamped to
		 * [1, MAX_SWAPCHAINS].
		 * @param ressourceManager A shared pointer to the RessourceManager,
		 * which is responsible for managing materials, textures, and other
		 * resources used in rendering. The Renderer interacts with the
		 * RessourceManager to access the necessary resources for rendering
		 * scenes, such as materials and textures associated with render
		 * objects.
		 * @param cullMode Face-culling policy baked into the pipelines created
		 * by this constructor. It is static pipeline state, so the value must
		 * be known here. Per-material overrides registered later through
		 * setMaterialCullMode() select the matching pipeline variant.
		 *
		 * @note The constructor may throw exceptions if resource creation
		 * fails, such as if the graphics pipeline or descriptor pool cannot be
		 * created successfully. Ensure that the provided DeviceContext and
		 * render pass are valid and properly initialized before constructing
		 * the Renderer.
		 */
		Renderer(std::shared_ptr<DeviceContext> deviceContext,
				 VkRenderPass renderPass, VkSampleCountFlagBits msaaSamples,
				 std::size_t perFrameSlotCount,
				 std::shared_ptr<RessourceManager> ressourceManager,
				 CullMode cullMode = CullMode::Back);

		~Renderer();

		/**
		 * @brief Destroys the Renderer and releases associated resources.
		 *
		 * This method is responsible for cleaning up all Vulkan resources
		 * associated with the Renderer, including the graphics pipeline,
		 * pipeline layout, descriptor set layout, descriptor pool, and any
		 * frames that were created. It takes a Vulkan device as a parameter to
		 * perform the necessary cleanup operations. Implement this method to
		 * ensure that all resources related to the Renderer are properly
		 * released when the Renderer is no longer needed.
		 *
		 * @param device The Vulkan device used to perform cleanup operations
		 * for the Renderer.
		 *
		 * @note This method should be called when the Renderer is being
		 * destroyed to ensure that all Vulkan resources are properly released
		 * and to prevent memory leaks. Make sure to handle any exceptions that
		 * may arise during resource cleanup to maintain stability in the
		 * application.
		 */
		void destroy(VkDevice device);

		/**
		 * @brief Hands replaced GPU resources over to the deferred deletion
		 * queue.
		 *
		 * A material update replaces its descriptor sets and textures while
		 * command buffers that already reference them may still be in flight.
		 * The renderer releases them once every frame that could reference
		 * them has completed; the descriptor sets are freed before the
		 * textures they bind are destroyed.
		 *
		 * @param descriptorSets Sets to free once the frames using them are
		 * done. Empty entries are accepted and skipped.
		 * @param descriptorPool Pool the sets were allocated from.
		 * @param textures Textures to destroy after the sets were freed.
		 *
		 * @note The caller must not keep using the resources afterwards; this
		 * method takes ownership of them. It is a sink that parks the
		 * resources in the renderer's internal queue, so it does not change
		 * the renderer's observable state.
		 */
		void deferMaterialCleanup(
			std::vector<VkDescriptorSet> descriptorSets,
			VkDescriptorPool descriptorPool,
			std::vector<std::shared_ptr<GPUTexture>> textures) const;

		/**
		 * @brief Registers a render object in the renderer's object registry.
		 *
		 * The renderer owns the registry of render objects drawn each frame.
		 * The object is assigned a unique object ID, which can later be used
		 * to remove it or to access it (e.g. for in-place mesh updates).
		 *
		 * @param object A shared pointer to the RenderObject to register.
		 * @return The unique object ID assigned to the render object.
		 */
		size_t addObject(std::shared_ptr<RenderObject> object);

		/**
		 * @brief Updates a render object in the renderer's object registry.
		 *
		 * The renderer owns the registry of render objects drawn each frame.
		 * The object is updated in-place using the provided object ID, which
		 * must correspond to an existing registered render object.
		 *
		 * @param object A shared pointer to the RenderObject to update.
		 * @param objectID The unique object ID of the render object to update.
		 * @return True if the update was successful, false otherwise.
		 */
		bool updateObject(std::shared_ptr<RenderObject> object,
						  size_t objectID);

		/**
		 * @brief Removes a render object from the renderer's registry.
		 *
		 * @param objectID The object ID of the render object to remove.
		 * @return True if the object was found and removed, false otherwise.
		 */
		bool removeObject(size_t objectID);

		/**
		 * @brief Retrieves a render object from the renderer's registry.
		 *
		 * @param objectID The object ID of the render object to retrieve.
		 * @return A shared pointer to the RenderObject if found, or nullptr if
		 * no object with the given ID exists.
		 */
		std::shared_ptr<RenderObject> getObject(size_t objectID) const;

		/**
		 * @brief Sets whether an object is drawn by offscreen passes.
		 *
		 * An object that samples a render target must opt out: drawing it
		 * into the same target would sample the image while the pass writes
		 * it, which is a feedback loop.
		 *
		 * @param objectID The object to update.
		 * @param visible True to draw the object in offscreen passes.
		 * @return True when the object was found.
		 */
		bool setObjectOffscreenVisible(size_t objectID, bool visible);

		/**
		 * @brief Draws a frame by recording command buffers and submitting them
		 * to the graphics queue.
		 *
		 * This method handles the rendering of a frame by updating the uniform
		 * buffer, recording the command buffer with the
		 * appropriate render pass and framebuffer, and submitting the command
		 * buffer to the graphics queue for execution. It takes references to
		 * the DeviceContext and ASwapchainContext as parameters to access the
		 * necessary resources and data for rendering. Implement this method to
		 * ensure that frames are rendered correctly based on the registered
		 * render objects and the swapchain context.
		 *
		 * @param deviceContext A reference to the DeviceContext, which provides
		 * access to the Vulkan device and related resources.
		 * @param swapchainContext A reference to the ASwapchainContext, which
		 * provides access to the swapchain and render pass for rendering
		 * operations.
		 *
		 * @return evan::Error::Ok on success. evan::Error::Suboptimal or
		 * evan::Error::SwapchainOutOfDate when the swapchain was recreated and
		 * the caller should retry on the next frame. Any other value is fatal
		 * (e.g. evan::Error::DeviceLost) and the caller should stop cleanly.
		 *
		 * @note This method should be called for each frame that needs to be
		 * rendered. Ensure that the DeviceContext and ASwapchainContext are
		 * properly initialized and contain valid data before calling this
		 * method to avoid rendering issues or exceptions during command buffer
		 * recording and submission.
		 */
		Error drawFrame(const DeviceContext &deviceContext,
						ASwapchainContext &swapchainContext);

		/**
		 * @brief Creates an offscreen color target that can be sampled.
		 *
		 * The first call builds the canonical offscreen render pass and the
		 * pipelines bound to it. Those pipelines are structurally compatible
		 * with every target created here, because all targets share the same
		 * attachment formats and single-sample setup, which is what lets the
		 * regular scene shaders also draw into a target.
		 *
		 * @param width Requested color image width, in pixels.
		 * @param height Requested color image height, in pixels.
		 * @return The render target, or nullptr when the renderer is not ready
		 * or its resources could not be created.
		 *
		 * @note Offscreen rendering works on every backend. It does not use
		 * the swapchain render pass, so it is independent from MSAA and
		 * multiview settings, and from the OpenXR stereo view mask.
		 */
		std::shared_ptr<RenderTarget> createRenderTarget(uint32_t width,
														 uint32_t height);

		/**
		 * @brief Renders every registered object from an arbitrary view into
		 * an offscreen render target.
		 *
		 * The draw uses the same registered objects, culling and sorting as
		 * drawFrame(), but records into @p target instead of a swapchain image
		 * and uses the pipelines bound to the offscreen render pass. The call
		 * is synchronous: it waits for the frames in flight that share its
		 * per-frame buffers, submits the offscreen work and waits for its
		 * completion. That makes it safe to sample the target in a later
		 * frame, and keeps the API usable at the lower cadence (10-15 Hz) of a
		 * second camera without stalling the main frame loop.
		 *
		 * @param deviceContext The device context used to submit the work.
		 * @param target The offscreen target to render into.
		 * @param view The view (pose, projection and viewport) to render from.
		 * @return Error::Ok on success, or a mapped error otherwise.
		 *
		 * @note Must be called from the same thread as drawFrame(), and not
		 * from inside a drawFrame() recording.
		 */
		Error drawOffscreen(const DeviceContext &deviceContext,
							RenderTarget &target,
							const utility::graphic::ViewF &view);

		/**
		 * @brief Set the scissor (clip) rectangle applied when recording.
		 *
		 * The rectangle is expressed in framebuffer pixels and clamped to the
		 * swapchain extent when a frame is recorded. It applies to every view
		 * recorded in a frame.
		 *
		 * @param rect The scissor rectangle to apply.
		 */
		void setScissor(const utility::graphic::ScissorRect &rect);

		/**
		 * @brief Clear the active scissor rectangle (restore the full extent).
		 */
		void clearScissor(void);

		/**
		 * @brief Clamp a scissor rectangle to a render target extent.
		 *
		 * Exposed so the clamping can be covered by a unit test without a
		 * device.
		 *
		 * @param rect The requested scissor rectangle, in pixels.
		 * @param extent The render target extent, in pixels.
		 * @return The clamped Vulkan scissor rectangle.
		 */
		[[nodiscard]] static VkRect2D
			clampScissor(const utility::graphic::ScissorRect &rect,
						 VkExtent2D extent);

		/**
		 * @brief Whether the view at @p viewIndex carries the in-flight fence
		 * for a submission group of @p viewCount views.
		 *
		 * @c drawFrame records and submits every view of a frame back-to-back
		 * and attaches the in-flight fence only to the last submission. The
		 * graphics queue executes submissions in order, so the last
		 * submission's completion implies every earlier view has completed;
		 * attaching the fence to every view would make the CPU wait for each
		 * eye in turn and reintroduce the P0-03 inter-eye stall.
		 *
		 * Exposed so the invariant can be covered by a unit test.
		 *
		 * @param viewIndex Index of the view within the submission group.
		 * @param viewCount Number of views in the submission group.
		 * @return True when the view is the last one of the group.
		 */
		[[nodiscard]] static bool
			viewOwnsInFlightFence(std::size_t viewIndex,
								  std::size_t viewCount) noexcept;

		/**
		 * @brief Retrieves the frame statistics of this renderer.
		 *
		 * Returns the live report window: CPU phase timings, per-view GPU pass
		 * times (when timestamp queries are available) and per-frame counters.
		 * The data accumulates in memory and is never logged per frame; the
		 * renderer itself emits one aggregated log record every
		 * EVAN_STATS_INTERVAL frames when EVAN_STATS is set. An application may
		 * read this accessor to draw its own debug overlay.
		 *
		 * The window is reset after each aggregated log record and by
		 * resetStats().
		 *
		 * @return The current frame statistics.
		 */
		[[nodiscard]] const FrameStats &getStats() const noexcept
		{
			return _stats;
		}

		/**
		 * @brief Starts a new statistics window.
		 *
		 * Clears the accumulated phase samples, counters and frame count; keeps
		 * the enabled/available flags.
		 */
		void resetStats() noexcept
		{
			_stats.resetWindow();
		}

		/**
		 * @brief Retrieves the Vulkan descriptor pool associated with the
		 * Renderer.
		 *
		 * This method returns the Vulkan descriptor pool that is used by the
		 * Renderer to allocate descriptor sets for rendering operations. The
		 * descriptor pool is a crucial resource for managing descriptor sets,
		 * which are used to bind resources such as uniform buffers and textures
		 * to the graphics pipeline. Implement this method to provide access to
		 * the descriptor pool for other components of the rendering system that
		 * may need to allocate descriptor sets.
		 *
		 * @return The Vulkan descriptor pool associated with the Renderer.
		 */
		VkDescriptorPool getDescriptorPool() const;

		/**
		 * @brief Retrieves the uniform buffer handles, one per frame in flight.
		 *
		 * The frames are created at construction and never replaced, so the
		 * handle list is cached and handed out by reference instead of being
		 * rebuilt on every call.
		 *
		 * @return The uniform buffer handles, in frame order.
		 */
		const std::vector<VkBuffer> &getUniformBuffers() const;

		/**
		 * @brief Retrieves the Vulkan descriptor set layout associated with the
		 * Renderer.
		 *
		 * This method returns the Vulkan descriptor set layout that defines the
		 * structure of the descriptor sets used by the Renderer. The descriptor
		 * set layout specifies the types and counts of resources that can be
		 * bound to the graphics pipeline, such as uniform buffers and textures.
		 * Implement this method to provide access to the descriptor set layout
		 * for other components of the rendering system that may need to create
		 * or manage descriptor sets based on this layout.
		 *
		 * @return The Vulkan descriptor set layout associated with the
		 * Renderer.
		 */
		VkDescriptorSetLayout getDescriptorSetLayout() const;

		/**
		 * @brief Enables or disables frustum and distance culling.
		 *
		 * When enabled, meshes whose bounds are fully outside the current
		 * view frustum (or beyond the maximum draw distance) are skipped
		 * before recording their draw commands. Disable for debugging: a
		 * wrong bound then never hides geometry.
		 *
		 * @param enabled True to cull, false to draw every mesh.
		 */
		void setCullingEnabled(bool enabled)
		{
			_cullingEnabled = enabled;
		}

		/**
		 * @brief Checks whether culling is currently enabled.
		 *
		 * @return True when culling is enabled.
		 */
		[[nodiscard]] bool isCullingEnabled() const
		{
			return _cullingEnabled;
		}

		/**
		 * @brief Enables or disables a transparent render-pass clear.
		 *
		 * Used by AR: the background becomes RGBA(0,0,0,0) so the runtime
		 * passthrough layer shows through. VR and desktop keep the opaque
		 * clear.
		 *
		 * @param enabled True for a transparent clear, false for the opaque
		 * clear.
		 */
		void setTransparentBackground(bool enabled)
		{
			_transparentBackground = enabled;
		}

		/**
		 * @brief Checks whether the render-pass clear is transparent.
		 *
		 * @return True when the transparent background is enabled.
		 */
		[[nodiscard]] bool isTransparentBackground() const
		{
			return _transparentBackground;
		}

		/**
		 * @brief Sets the maximum draw distance for distance culling.
		 *
		 * Meshes whose bounding sphere is entirely beyond this distance from
		 * the view are culled. A value of 0 disables distance culling.
		 *
		 * @param maxDistance Maximum draw distance in world units (0 disables).
		 */
		void setMaxDrawDistance(float maxDistance)
		{
			_maxDrawDistance = maxDistance;
		}

		/**
		 * @brief Retrieves the maximum draw distance.
		 *
		 * @return The maximum draw distance (0 means disabled).
		 */
		[[nodiscard]] float getMaxDrawDistance() const
		{
			return _maxDrawDistance;
		}

		/**
		 * @brief Enables or disables merging of identical meshes.
		 *
		 * The per-object transform always reaches the GPU: every mesh is drawn
		 * with the model matrix of its own slot in the per-view instance
		 * buffer, whether or not this flag is set. This flag only controls
		 * batching: when enabled, consecutive meshes sharing the same geometry
		 * (pipeline, material, vertex and index buffers) are merged into a
		 * single vkCmdDrawIndexed with instanceCount > 1.
		 *
		 * Merging is only correct with a vertex shader that consumes the
		 * per-instance matrix (locations 3 to 6): such a shader places each
		 * instance at its own transform, while a shader ignoring the instance
		 * data would draw every instance of the run at the same place. The
		 * renderer therefore merges a run only when the bound shader declares
		 * that matrix (see `GPUShader::declaresInstanceInputs`), so enabling
		 * this flag is safe for every shader and only shaders that opt in
		 * through their input interface are batched.
		 *
		 * Enabled by default: the geometry cache makes objects built from the
		 * same mesh share their buffers, and this flag turns that sharing into
		 * a single draw.
		 *
		 * @param enabled True to merge identical meshes into instanced draws.
		 */
		void setInstancingEnabled(bool enabled)
		{
			_mergeIdenticalRuns = enabled;
		}

		/**
		 * @brief Checks whether identical meshes are merged into one draw.
		 *
		 * @return True when consecutive identical meshes are merged.
		 */
		[[nodiscard]] bool isInstancingEnabled() const
		{
			return _mergeIdenticalRuns;
		}

		/**
		 * @brief Enables or disables indirect drawing.
		 *
		 * When enabled, the sorted draws are written into the per-frame
		 * indirect buffer and submitted with vkCmdDrawIndexedIndirect, one
		 * call per consecutive group sharing the same pipeline/descriptor/
		 * vertex state. Disabled by default.
		 *
		 * @param enabled True to batch draws through the indirect buffer.
		 */
		void setIndirectDrawingEnabled(bool enabled)
		{
			_indirectDrawingEnabled = enabled;
		}

		/**
		 * @brief Checks whether indirect drawing is enabled.
		 *
		 * @return True when indirect drawing is enabled.
		 */
		[[nodiscard]] bool isIndirectDrawingEnabled() const
		{
			return _indirectDrawingEnabled;
		}

		/**
		 * @brief Identifies one graphics pipeline variant.
		 *
		 * A variant is the triple of a shader, a blend mode and a face-culling
		 * mode: the opaque and the alpha-blended pipelines of a shader share
		 * their shader modules, layout and vertex input, and differ only in
		 * the fixed-function color blend and depth write state. The culling
		 * mode is part of the key because it is static rasterization state,
		 * which is what keeps it out of VK_DYNAMIC_STATE_CULL_MODE.
		 */
		struct PipelineVariant {
			uint32_t shaderID	= 0;
			BlendMode blendMode = BlendMode::Opaque;
			CullMode cullMode	= CullMode::Back;

			/**
			 * @brief Orders variants so they can be stored in a std::map.
			 *
			 * @param other The variant to compare against.
			 * @return True when this variant sorts before @p other.
			 */
			bool operator<(const PipelineVariant &other) const
			{
				if (shaderID != other.shaderID) {
					return shaderID < other.shaderID;
				}
				if (blendMode != other.blendMode) {
					return static_cast<int>(blendMode)
						< static_cast<int>(other.blendMode);
				}
				return static_cast<int>(cullMode)
					< static_cast<int>(other.cullMode);
			}
		};

		/**
		 * @brief Overrides the blend mode used for a shader.
		 *
		 * Materials decide their own blend mode (see
		 * utility::graphic::Material::getAlphaMode and
		 * GPUMaterial::getBlendMode), which covers assets that declare their
		 * transparency. This setter is the escape hatch for shaders whose alpha
		 * behaviour is not described by the material, for instance a shader
		 * that derives its transparency from something other than the albedo
		 * texture.
		 *
		 * The override applies to the next recorded frame; the pipelines of
		 * both variants already exist.
		 *
		 * @param shaderID The shader whose draws are switched.
		 * @param blendMode The blend mode used for every draw of that shader.
		 */
		void setShaderBlendMode(uint32_t shaderID, BlendMode blendMode);

		/**
		 * @brief Retrieves the blend mode used for a shader.
		 *
		 * @param shaderID The shader to look up.
		 * @return The blend mode resulting from setShaderBlendMode(), or
		 * BlendMode::Opaque when no override was registered.
		 */
		[[nodiscard]] BlendMode getShaderBlendMode(uint32_t shaderID) const;

		/**
		 * @brief Retrieves the face-culling mode the pipelines were built
		 * with.
		 *
		 * This is the construction-time policy after the EVAN_CULL_MODE
		 * environment override, not the per-material override of a specific
		 * material.
		 *
		 * @return The renderer-wide face-culling mode.
		 */
		[[nodiscard]] CullMode getCullMode() const
		{
			return _cullMode;
		}

		/**
		 * @brief Overrides the face-culling mode of one material.
		 *
		 * The renderer-wide mode is the default; this override is the escape
		 * hatch for content whose faces are not oriented like the closed meshes
		 * of the samples. A camera-facing quad or any other single-sided
		 * geometry drawn with the back-face policy sets CullMode::None here.
		 *
		 * The override is keyed by the uploaded material ID, survives the
		 * RessourceManager refresh of that material, and applies from the next
		 * recorded frame. All three culling-mode variants already exist for
		 * each pipeline, so no pipeline is created on the spot.
		 *
		 * @param materialID The material whose draws change policy.
		 * @param cullMode The face-culling mode used for that material.
		 *
		 * @note Not to be confused with setCullingEnabled(), which enables or
		 * disables frustum and distance culling.
		 */
		void setMaterialCullMode(uint32_t materialID, CullMode cullMode);

		/**
		 * @brief Restores the renderer-wide face-culling mode for a material.
		 *
		 * @param materialID The material whose override is removed.
		 */
		void clearMaterialCullMode(uint32_t materialID);

		/**
		 * @brief Retrieves the face-culling override of a material.
		 *
		 * @param materialID The material to look up.
		 * @return The override set by setMaterialCullMode(), or std::nullopt
		 * when the material follows the renderer-wide mode.
		 */
		[[nodiscard]] std::optional<CullMode>
			getMaterialCullMode(uint32_t materialID) const;

		/**
		 * @brief Sets the ordering strategy used for opaque draws.
		 *
		 * @param mode The ordering strategy to use.
		 */
		void setOpaqueSortMode(OpaqueSortMode mode)
		{
			_opaqueSortMode = mode;
		}

		/**
		 * @brief Retrieves the ordering strategy used for opaque draws.
		 *
		 * @return The current ordering strategy.
		 */
		[[nodiscard]] OpaqueSortMode getOpaqueSortMode() const
		{
			return _opaqueSortMode;
		}

		protected:
		std::map<PipelineVariant, VkPipeline>
			_pipelines;	   ///< Graphics pipeline per (shader, blend mode)
						   ///< variant. Each shader has an opaque and an
						   ///< alpha-blended pipeline so that blending and
						   ///< depth writes are only enabled for the draws that
						   ///< need them.

		std::map<uint32_t, VkPipelineLayout>
			_pipelineLayouts;	 ///< A map of pipeline layer identifiers to
								 ///< Vulkan pipeline layout objects. This map
								 ///< is used to manage different pipeline
								 ///< layouts for rendering operations based on
								 ///< the pipeline layer associated with render
								 ///< objects. Each entry in the map corresponds
								 ///< to a specific pipeline layer and its
								 ///< associated Vulkan pipeline layout, which
								 ///< defines the interface between shader
								 ///< stages and the resources bound to the
								 ///< graphics pipeline for rendering objects
								 ///< that belong to that layer.

		/**
		 * @brief A collection of frames used for rendering.
		 *
		 * This member variable holds a vector of Frame objects that are used by
		 * the Renderer to manage the rendering of frames. Each Frame contains
		 * the necessary Vulkan resources, such as command buffers and
		 * synchronization objects, for rendering operations. The Renderer uses
		 * this collection of frames to handle multiple frames in flight and to
		 * ensure proper synchronization between rendering operations.
		 */
		std::vector<std::shared_ptr<Frame>> _frames;

		/**
		 * @brief The device context used to create this renderer's resources.
		 *
		 * Kept alive for the lifetime of the Renderer so that frames created
		 * from it can safely destroy their Vulkan resources on destruction.
		 */
		std::shared_ptr<DeviceContext> _deviceContext;

		/**
		 * @brief The index of the current frame being rendered.
		 *
		 * This member variable keeps track of the index of the current frame
		 * being rendered in the _frames vector. It is used to manage
		 * synchronization and to ensure that the correct frame resources are
		 * accessed during rendering operations. The Renderer updates this index
		 * as it cycles through the frames for rendering.
		 */
		uint32_t _currentFrameIndex;

		/**
		 * @brief Frame statistics window (CPU phases, counters, GPU passes).
		 *
		 * Disabled by default through EVAN_STATS; see FrameStats. The renderer
		 * fills the phases while drawing and emits one aggregated record every
		 * EVAN_STATS_INTERVAL frames.
		 */
		FrameStats _stats;

		/**
		 * @brief Nanoseconds per GPU timestamp tick, cached at construction.
		 */
		float _timestampPeriod = 0.0f;

		/**
		 * @brief Number of valid bits in a GPU timestamp, cached at
		 * construction.
		 */
		uint32_t _timestampValidBits = 0;

		/**
		 * @brief Vulkan descriptor set layout used for rendering operations.
		 *
		 * This member variable holds the Vulkan descriptor set layout that
		 * defines the structure of the descriptor sets used by the Renderer.
		 * The descriptor set layout specifies the types and counts of resources
		 * that can be bound to the graphics pipeline, such as uniform buffers
		 * and textures. It is essential for configuring how resources are
		 * accessed by shaders and how they are organized in the graphics
		 * pipeline during rendering operations.
		 */
		VkDescriptorSetLayout _descriptorSetLayout;

		/**
		 * @brief Vulkan descriptor pool used for allocating descriptor sets.
		 *
		 * This member variable holds the Vulkan descriptor pool that is used by
		 * the Renderer to allocate descriptor sets for rendering operations.
		 * The descriptor pool is a crucial resource for managing descriptor
		 * sets, which are used to bind resources such as uniform buffers and
		 * textures to the graphics pipeline. It is essential for ensuring that
		 * the Renderer can efficiently manage and allocate descriptor sets as
		 * needed during rendering operations.
		 */
		VkDescriptorPool _descriptorPool;

		/**
		 * @brief Uniform buffer handles, one per frame in flight.
		 *
		 * Cached at construction (the frame collection is fixed afterwards)
		 * so getUniformBuffers() hands out a reference instead of rebuilding
		 * the vector on every call.
		 */
		std::vector<VkBuffer> _uniformBuffers;

		/**
		 * @brief The registry of render objects owned by the renderer.
		 *
		 * Dense slot map keyed by the opaque handles returned from
		 * addObject(): O(1) resolution, linear iteration over contiguous
		 * storage for the per-frame draw-list build, and handles that stay
		 * invalid after their object was removed. This is the single owner of
		 * the renderable content registered by the application.
		 */
		ObjectRegistry<RenderObject> _objects;

		/**
		 * @brief The active scissor rectangle, in framebuffer pixels.
		 *
		 * When set, it is clamped to the swapchain extent and applied to every
		 * view recorded in a frame instead of the full-extent default.
		 */
		std::optional<utility::graphic::ScissorRect> _scissor;

		private:
		/**
		 * @brief Releases the deferred resources whose frames have completed.
		 *
		 * Called once per frame, after the fence of the frame slot about to be
		 * reused has signalled.
		 */
		void flushDeferredDeletions();

		/**
		 * @brief Updates the uniform buffer with scene data for the current
		 * frame.
		 *
		 * This method is responsible for updating the uniform buffer with the
		 * view data for the current frame being rendered.
		 * It takes the current view as parameter to access the relevant data
		 * needed for updating the uniform buffer. Implement this method to
		 * ensure that the uniform buffer contains the correct data for
		 * rendering in each frame.
		 */
		void updateUniformBuffer(const utility::graphic::ViewF &view,
								 std::size_t viewSlot);

		/**
		 * @brief Updates one uniform slot with the matrices of every view.
		 *
		 * Used by the multiview path: all eyes are written into one slot and
		 * the vertex shader selects the entry through gl_ViewIndex.
		 *
		 * @param views The views covered by the single pass, in view order.
		 * @param viewSlot Index of the uniform slot to write, always 0 today.
		 */
		void updateMultiviewUniformBuffer(
			const std::vector<utility::graphic::ViewF> &views,
			std::size_t viewSlot);

		/**
		 * @brief Fills the frame scratch with the registered scene.
		 *
		 * Flattens every drawable object into the scratch mesh, transform and
		 * world-bounds lists. Shared by the swapchain and offscreen paths so
		 * both draw the same content, except for objects that opted out of
		 * offscreen passes.
		 *
		 * @param offscreenWhen true, skips objects whose offscreen visibility
		 * is disabled.
		 */
		void buildMeshList(bool offscreen = false);

		/**
		 * @brief Records the command buffer for rendering a frame.
		 *
		 * This method records the commands that draw the flattened scene into
		 * the given framebuffer. It is shared by the swapchain path (which
		 * records the frame's own command buffers) and the offscreen path
		 * (which records the target's command buffer).
		 *
		 * @param frame The frame owning the uniform, instance and indirect
		 * buffers referenced by the recording.
		 * @param commandBuffer The command buffer to record. It must be reset
		 * by the caller.
		 * @param renderPass The render pass the framebuffer belongs to.
		 * @param framebuffer The framebuffer to render into.
		 * @param extent The extent of the render area.
		 * @param viewSlot The per-view buffer slot to use.
		 * @param descriptorSetIndex The per-frame material descriptor set slot.
		 * @param views The views covered by this pass: one in the fallback
		 * path, every eye in multiview mode. Culling keeps a mesh visible when
		 * any of them can see it.
		 * @param meshes The frame's flattened mesh list, one entry per mesh of
		 * every registered object in registry order.
		 * @param transforms The world transform of each flattened mesh,
		 * parallel to @p meshes.
		 * @param pipelines The pipeline set to draw with: the swapchain
		 * pipelines or the offscreen ones.
		 * @param recordStats Whether to write timestamp queries and fold the
		 * draw counters into the statistics window.
		 * @param readAfterPass When not VK_NULL_HANDLE, an image barrier is
		 * recorded at the end of the command buffer so the image can be sampled
		 * afterwards.
		 * @param applyScissor Whether the renderer-wide scissor applies. It is
		 * meant for the main viewport, so offscreen passes ignore it.
		 *
		 * @note The world-space extents used for culling are read from
		 * `DrawListScratch::worldBounds`, parallel to @p meshes: the caller
		 * transforms them once per object per frame because they do not depend
		 * on the view.
		 */
		void recordCommandBuffer(
			Frame &frame, VkCommandBuffer commandBuffer,
			VkRenderPass renderPass, VkFramebuffer framebuffer,
			VkExtent2D extent, std::size_t viewSlot,
			std::size_t descriptorSetIndex,
			std::span<const utility::graphic::ViewF> views,
			std::span<GPUMesh *const> meshes,
			std::span<const glm::mat4> transforms,
			const std::map<PipelineVariant, VkPipeline> &pipelines,
			bool recordStats, VkImage readAfterPass = VK_NULL_HANDLE,
			bool applyScissor = true);

		/**
		 * @brief Builds the shared offscreen render pass.
		 *
		 * The render pass is single-sampled and has the same color/depth
		 * attachment structure for every target, which is what keeps the
		 * offscreen pipelines compatible across targets.
		 *
		 * @return True on success.
		 */
		bool createOffscreenRenderPass();

		/**
		 * @brief Creates the offscreen pipelines for every registered shader.
		 *
		 * Missing variants are created incrementally, so callers may add
		 * shaders before the first offscreen target is requested.
		 *
		 * @return True on success.
		 */
		bool createOffscreenPipelines();

		/**
		 * @brief Emits the aggregated statistics record when a window is due.
		 *
		 * Called once per drawn frame. When the frame count reaches
		 * statsLogInterval(), one info() record with the window averages and
		 * counters is emitted and the window is reset. Never called per mesh
		 * and never flushes explicitly.
		 */
		void reportStatsIfDue();

		/**
		 * @brief Folds completed GPU timestamp queries into the statistics.
		 *
		 * Called at the start of a frame, right after the frame slot's
		 * in-flight fence signalled: the submissions that wrote the queries of
		 * that slot have completed at that point. Reads with
		 * VK_QUERY_RESULT_WITH_AVAILABILITY_BIT and skips unavailable queries
		 * instead of blocking.
		 *
		 * @param frame The frame whose query pool is read.
		 */
		void readGpuTimestamps(const Frame &frame);

		/**
		 * @brief Drops the per-material draw-state cache.
		 *
		 * Called when a per-material pipeline selection changes, so the next
		 * frame re-resolves affected materials instead of drawing with the
		 * cached pipeline.
		 */
		void invalidateMaterialCache();

		/**
		 * @brief Creates the Vulkan descriptor set layout for rendering
		 * operations.
		 *
		 * This method initializes the Vulkan descriptor set layout that defines
		 * the structure of the descriptor sets used by the Renderer. The
		 * descriptor set layout specifies the types and counts of resources
		 * that can be bound to the graphics pipeline, such as uniform buffers
		 * and textures. Implement this method to ensure that the Renderer has a
		 * properly configured descriptor set layout for managing resources
		 * during rendering operations.
		 */
		void createDescriptorSetLayout(VkDevice device);

		/**
		 * @brief Creates the Vulkan graphics pipeline for rendering operations.
		 *
		 * This method initializes the Vulkan graphics pipeline that is used by
		 * the Renderer to perform rendering operations. The graphics pipeline
		 * defines the stages of the rendering process, including vertex input,
		 * vertex shader, fragment shader, and output merger stages. It takes
		 * references to the Vulkan device, render pass, and MSAA sample count
		 * as parameters to configure the graphics pipeline accordingly.
		 * Implement this method to ensure that the Renderer has a properly
		 * configured graphics pipeline for rendering scenes with the specified
		 * render pass and MSAA settings.
		 */
		void createGraphicsPipelines(
			VkDevice device, VkRenderPass renderPass,
			VkSampleCountFlagBits msaaSamples,
			std::map<PipelineVariant, VkPipeline> &pipelines,
			bool createLayouts = true);

		/**
		 * @brief Creates the Vulkan descriptor pool for allocating descriptor
		 * sets.
		 *
		 * This method initializes the Vulkan descriptor pool that is used by
		 * the Renderer to allocate descriptor sets for rendering operations.
		 * The descriptor pool is a crucial resource for managing descriptor
		 * sets, which are used to bind resources such as uniform buffers and
		 * textures to the graphics pipeline. It takes references to the Vulkan
		 * device and the material count as parameters to configure the
		 * descriptor pool accordingly. Implement this method to ensure that the
		 * Renderer has a properly configured descriptor pool for managing and
		 * allocating descriptor sets during rendering operations.
		 */
		void createDescriptorPool(VkDevice device, uint32_t materialCount);

		/**
		 * @brief The renderer's reusable per-frame scratch storage.
		 *
		 * Defined in Renderer.cpp and created at construction. Reused every
		 * frame with its capacity preserved, which removes the steady-state
		 * heap traffic of the draw-list build (per-view draw and frustum
		 * lists, the flattened mesh list and the multiview view list).
		 */
		std::unique_ptr<DrawListScratch> _drawScratch;

		std::shared_ptr<RessourceManager>
			_ressourceManager;	  ///< A shared pointer to the RessourceManager,
								  ///< which is responsible for managing
								  ///< materials, textures, and other resources
								  ///< used in rendering. The Renderer interacts
								  ///< with the RessourceManager to access the
								  ///< necessary resources for rendering scenes,
								  ///< such as materials and textures associated
								  ///< with render objects. This member variable
								  ///< allows the Renderer to efficiently manage
								  ///< and utilize resources during the
								  ///< rendering process.

		/**
		 * @brief Whether frustum and distance culling are active.
		 */
		bool _cullingEnabled = true;

		/**
		 * @brief Whether the render pass clears to RGBA(0,0,0,0).
		 *
		 * AR enables this so passthrough shows through empty areas. Desktop
		 * and VR keep the opaque clear.
		 */
		bool _transparentBackground = false;

		/**
		 * @brief Maximum draw distance for distance culling (0 disables it).
		 */
		float _maxDrawDistance = 0.0f;

		/**
		 * @brief Whether consecutive identical meshes are merged into a single
		 * instanced draw. The per-object transform is uploaded to the GPU
		 * whether or not this is set; see setInstancingEnabled. Merging also
		 * requires the bound shader to declare the instance matrix.
		 */
		bool _mergeIdenticalRuns = true;

		/**
		 * @brief Whether draws are batched through an indirect draw buffer.
		 */
		bool _indirectDrawingEnabled = false;

		/**
		 * @brief Per-shader blend mode overrides declared by the application.
		 *
		 * A shader missing from the map uses the blend mode derived from the
		 * material of each mesh.
		 */
		std::map<uint32_t, BlendMode> _shaderBlendModes;

		/**
		 * @brief Per-material face-culling overrides declared by the
		 * application.
		 *
		 * A material missing from the map uses @c _cullMode.
		 */
		std::map<uint32_t, CullMode> _materialCullModes;

		/**
		 * @brief Renderer-wide face-culling mode baked into the pipelines.
		 */
		CullMode _cullMode = CullMode::Back;

		/**
		 * @brief Ordering strategy applied to the opaque draws of a frame.
		 */
		OpaqueSortMode _opaqueSortMode = OpaqueSortMode::FrontToBack;

		/**
		 * @brief The render pass offscreen pipelines are created against.
		 *
		 * It is structurally identical to every RenderTarget render pass (same
		 * single-sampled color/depth attachments and subpass), so one
		 * pipeline set serves every target.
		 */
		VkRenderPass _offscreenRenderPass = VK_NULL_HANDLE;

		/**
		 * @brief The depth format shared by the offscreen render pass and
		 * every target.
		 */
		VkFormat _offscreenDepthFormat = VK_FORMAT_UNDEFINED;

		/**
		 * @brief The graphics pipelines bound to the offscreen render pass.
		 *
		 * Keyed exactly like _pipelines; created lazily by
		 * createOffscreenPipelines().
		 */
		std::map<PipelineVariant, VkPipeline> _offscreenPipelines;

		/**
		 * @brief Whether the offscreen render pass and pipelines exist.
		 */
		bool _offscreenPipelinesReady = false;
	};
}	 // namespace evan
