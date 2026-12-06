/*
** ETIB PROJECT, 2026
** xider
** File description:
** RenderObject
*/

#pragma once

#include <utility/graphic/mesh.hpp>

#include <utility/logging/loggable.hpp>
#include <utility/logging/default_logger.hpp>

#include <map>

#include "DeviceContext.hpp"
#include "GPUMesh.hpp"

#include <glm/glm.hpp>

namespace evan
{
	/**
	 * @brief A Renderable object. It is a simple interface between our
	 * core renderer and on-top built objects
	 * (such as texts, basic shapes and 3d objects)
	 */
	class RenderObject:
		protected utility::logging::Loggable<RenderObject,
											 utility::logging::DefaultLogger>
	{
		public:
		/**
		 * @brief Constructor: creates a single renderable object using
		 * its meshes and its associated material ID.
		 *
		 * @param deviceContext A shared pointer to the DeviceContext, which
		 * provides access to Vulkan device resources and operations needed for
		 * creating GPU resources for the render object.
		 * @param rawObjects A map of mesh IDs to utility::graphic::Mesh
		 * objects, representing the raw mesh data that will be used to create
		 * the GPU meshes for this render object. Each entry in the map
		 * corresponds to a mesh that will be rendered as part of this object,
		 * and the mesh data will be processed and uploaded to the GPU to create
		 * the corresponding GPUMesh instances.
		 * @param pipelineLayer A string representing the pipeline layer
		 * associated with this render object, which can be used to determine
		 * which shader program and rendering configurations should be applied
		 * when rendering this object. The pipeline layer can be used to group
		 * render objects with similar rendering requirements together, allowing
		 * for efficient batching and state management in the rendering process.
		 *
		 * @note The meshes are obtained from the geometry cache of
		 * @p deviceContext, so objects built from identical mesh content
		 * share their vertex and index buffers instead of uploading them
		 * once each.
		 */
		RenderObject(
			std::shared_ptr<DeviceContext> deviceContext,
			const std::map<uint32_t, utility::graphic::Mesh> &rawObjects,
			const std::string &pipelineLayer);

		/**
		 * @brief Destructor for the RenderObject.
		 */
		~RenderObject();

		/**
		 * @brief Destroys the GPU resources associated with this RenderObject,
		 * such as the GPUMesh instances. This method should be called when the
		 * render object is no longer needed to free up GPU resources and
		 * prevent memory leaks.
		 *
		 * @param device The Vulkan device used for resource management, which
		 * is required to clean up GPU resources associated with the GPUMesh
		 * instances. It is assumed that the Vulkan device is properly
		 * initialized and can be used to manage GPU resources for cleanup.
		 *
		 * @note The method assumes that the GPUMesh instances were created
		 * using the same device context and are associated with the provided
		 * device for cleanup. It is important to ensure that all GPU resources
		 * are properly released to maintain efficient resource usage and
		 * prevent memory leaks in the rendering process.
		 */
		void destroy(VkDevice device);

		/**
		 * @brief Sets the model transform on every mesh of this object.
		 *
		 * Applies the same model matrix to each GPUMesh owned by this object.
		 * The renderer uploads it on every frame, so the transform reaches the
		 * vertex shader without touching the vertex data.
		 *
		 * @param transform The 4x4 model matrix applied to every mesh.
		 *
		 * @note The transform is stored on the object, not only on its
		 * meshes: a GPUMesh may be shared with other objects through the
		 * geometry cache, and each of them places it at its own transform.
		 */
		void setTransform(const glm::mat4 &transform);

		/**
		 * @brief Retrieves the model transform of this object.
		 *
		 * @return The 4x4 model matrix applied to every mesh of this object.
		 */
		[[nodiscard]] const glm::mat4 &getTransform() const;

		/**
		 * @brief Updates the meshes of this object in place.
		 *
		 * Re-uses the already-allocated GPU vertex buffers whenever the
		 * topology (mesh count, vertex count and index count) is unchanged,
		 * avoiding buffer creation and destruction. When the topology differs,
		 * returns false so the caller can rebuild the object instead.
		 *
		 * A mesh whose geometry is shared with another object is detached
		 * first: the update builds a private `GPUMesh` from the new data and
		 * leaves the shared one untouched, so updating this object never
		 * changes the geometry of another one.
		 *
		 * @param rawObjects A map of material IDs to the new mesh data, with
		 * the same layout used by the constructor.
		 * @return True when every mesh was updated in place, false when the
		 * topology changed and a rebuild is required.
		 */
		bool updateMeshes(
			const std::map<uint32_t, utility::graphic::Mesh> &rawObjects);

		/**
		 * @brief Retrieves the vector of GPUMesh instances associated with this
		 * RenderObject. Each GPUMesh represents a mesh that will be rendered as
		 * part of this object, and contains the necessary GPU resources for
		 * rendering.
		 *
		 * @return A constant reference to a vector of GPUMesh instances
		 * representing the meshes associated with this RenderObject. These
		 * GPUMesh instances can be used for rendering operations and contain
		 * the necessary GPU resources for rendering the meshes.
		 */
		[[nodiscard]] const std::vector<std::shared_ptr<GPUMesh>> &
			getMeshes() const;

		/**
		 * @brief Retrieves the pipeline layer associated with this
		 * RenderObject. The pipeline layer is a string that can be used to
		 * determine which shader program and rendering configurations should be
		 * applied when rendering this object. It can be used to group render
		 * objects with similar rendering requirements together for efficient
		 * batching and state management in the rendering process.
		 *
		 * @return A string representing the pipeline layer associated with this
		 * RenderObject, which can be used to determine rendering configurations
		 * for this object during the rendering process.
		 */
		[[nodiscard]] const std::string &getPipelineLayer() const;

		/**
		 * @brief Sets whether the object is drawn by offscreen render targets.
		 *
		 * Objects that sample a render target must be excluded from the
		 * offscreen pass that fills it: sampling the image a pass is writing
		 * is a feedback loop. The default is visible, so only the displaying
		 * object has to opt out.
		 *
		 * @param visible True to draw the object in offscreen passes.
		 */
		void setOffscreenVisible(bool visible) noexcept;

		/**
		 * @brief Whether the object is drawn by offscreen render targets.
		 *
		 * @return True when offscreen passes draw the object.
		 */
		[[nodiscard]] bool isOffscreenVisible() const noexcept;

		protected:
		/**
		 * Model transform applied to every mesh of this object.
		 *
		 * It is stored on the object rather than read back from the meshes
		 * because a mesh may be shared with other objects through the
		 * geometry cache: each object places the shared geometry at its own
		 * transform.
		 */
		glm::mat4 _transform = glm::mat4(1.0f);

		/**
		 * @brief Whether offscreen render passes draw this object.
		 */
		bool _offscreenVisible = true;

		/**
		 * Device the meshes of this object were created on.
		 *
		 * Kept so an in-place update can detach a mesh that is shared with
		 * another object (see updateMeshes) without the caller having to
		 * hand the device context back.
		 */
		std::shared_ptr<DeviceContext> _deviceContext;

		std::vector<std::shared_ptr<GPUMesh>>
			_meshes;	///< A vector of GPUMesh instances representing the
						///< meshes associated with this RenderObject. Each
						///< GPUMesh contains the necessary GPU resources for
						///< rendering a mesh that is part of this object.
		std::string
			_pipelineLayer;	   ///< A string representing the pipeline layer
							   ///< associated with this RenderObject, which can
							   ///< be used to determine rendering
							   ///< configurations for this object during the
							   ///< rendering process. The pipeline layer can be
							   ///< used to group render objects with similar
							   ///< rendering requirements together for
							   ///< efficient batching and state management in
							   ///< the rendering process.
	};
}	 // namespace evan
