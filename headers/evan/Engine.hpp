/*
** ETIB PROJECT, 2026
** evan
** File description:
** Engine
*/

#pragma once

#include <chrono>
#include <utility/graphic/material.hpp>

#include "evan/Version.hpp"

#include "evan/DeviceContext.hpp"
#include "evan/MovementEvent.hpp"
#include "evan/RenderSettings.hpp"
#include "evan/RenderTarget.hpp"
#include "evan/Renderer.hpp"
#include "evan/ASwapchainContext.hpp"
#include "evan/IPlatform.hpp"

#include <glm/glm.hpp>

#include <utility/graphic/model.hpp>
#include <utility/graphic/primitive.hpp>
#include <utility/graphic/view.hpp>
#include <utility/graphic/text/text.hpp>

#include <utility/ressource_provider.hpp>

#include <utility/event/event.hpp>
#include <utility/event/keyboard_event.hpp>
#include <utility/event/mouse_motion_event.hpp>
#include <utility/event/mouse_button_event.hpp>
#include <utility/event/hand_motion_event.hpp>
#include <utility/event/hand_thumb_stick_event.hpp>

#include <utility/logging/loggable.hpp>
#include <utility/logging/default_logger.hpp>

#include <utility/engine.hpp>

#include "RenderObject.hpp"
#include "RessourceManager.hpp"

#include <string>
#include <memory>
#include <vector>

namespace evan
{
	/**
	 * @brief The Engine class is the main entry point for the Evan Engine. It
	 * manages the core components of the engine, including the device context,
	 * renderer, swapchain context, and platform abstraction. The
	 * Engine class is responsible for initializing these components, running
	 * the main loop of the engine, and providing methods for updating and
	 * rendering its render objects. It serves as the central hub for managing
	 * the engine's functionality and orchestrating the various subsystems to
	 * create a cohesive experience.
	 *
	 * The Engine class provides a high-level interface for interacting with
	 * the engine, allowing users to add render objects, handle updates, and
	 * manage rendering without needing to directly interact with the
	 * lower-level components. It abstracts away the complexities of Vulkan and
	 * platform-specific details, providing a more user-friendly API for
	 * developers using the Evan Engine.
	 *
	 * The Engine class is designed to be extensible and modular, allowing for
	 * future enhancements and additions to the engine's capabilities. It can be
	 * extended to support additional features such as physics, audio, or
	 * networking, while still maintaining a clear separation of concerns
	 * between different subsystems of the engine.
	 *
	 * Overall, the Engine class serves as the backbone of the Evan Engine,
	 * providing a structured and organized way to manage the various components
	 * and functionalities of the engine while offering a user-friendly
	 * interface for developers to create their applications.
	 *
	 * @note The Engine class is currently in its early stages of development,
	 * and additional features and improvements are expected to be added in
	 * future iterations of the engine. The current implementation focuses on
	 * establishing the core structure and functionality of the engine, with
	 * plans for further enhancements and optimizations in the future.
	 */
	class Engine: public utility::Engine
	{
		public:
		/**
		 * @brief Constructs a new Engine object with default settings. This
		 * constructor initializes the engine with default parameters, such as a
		 * default window name, width, and height. It sets up the necessary
		 * components of the engine, including the device context, renderer,
		 * swapchain context, and platform abstraction, using default
		 * configurations. This constructor is useful for quickly getting
		 * started with the engine without needing to specify custom parameters.
		 *
		 * @param ressourceProvider A shared pointer to a RessourceProvider
		 * object, which is responsible for managing the loading and
		 * synchronization of GPU resources such as materials and textures. The
		 * RessourceProvider interacts with the utility::RessourceProvider to
		 * load resources from disk or other sources, and creates corresponding
		 * GPU resources using the DeviceContext. It provides methods for
		 * synchronizing resources, retrieving specific materials or textures by
		 * ID, and managing the lifecycle of GPU resources to ensure efficient
		 * memory usage and performance in the rendering process.
		 * @param platform A shared pointer to an IPlatform object, which
		 * provides an abstraction layer for platform-specific operations. The
		 * IPlatform interface defines methods for window management, input
		 * handling, and other platform-dependent functionality, allowing the
		 * engine to be portable across different operating systems and
		 * platforms.
		 *
		 * @param settings Construction-time rendering configuration.
		 *
		 * @note The sample count in @p settings is applied before the swapchain
		 * and its render pass are created, because both bake the attachment
		 * sample count. Changing it later requires recreating the engine.
		 *
		 * @note The Engine class is designed to be flexible and extensible,
		 * allowing for future enhancements and additions to the engine's
		 * capabilities. The current implementation focuses on establishing the
		 * core structure and functionality of the engine, with plans for
		 * further improvements and optimizations in the future.
		 */
		Engine(std::shared_ptr<utility::RessourceProvider> ressourceProvider,
			   std::shared_ptr<IPlatform> platform,
			   RenderSettings settings = {});

		~Engine();

		/**
		 * @brief Sets the model transform of an object in the current scene.
		 *
		 * The transform is stored per mesh and is always applied on the GPU:
		 * the engine writes it into the frame's instance buffer and every draw
		 * addresses it through firstInstance, so the vertex shader applies it
		 * for every object, whether or not batching is enabled.
		 *
		 * Geometry is therefore expected in local space. World-baked geometry
		 * still renders, but its pose can only change by rebuilding the vertex
		 * buffer, which is exactly what per-object transforms remove.
		 *
		 * @param objectID The identifier returned by addText/addMesh/addObject.
		 * @param transform The 4x4 model matrix to apply to the object.
		 * @return True when the object was found and updated.
		 */
		bool setObjectTransform(size_t objectID, const glm::mat4 &transform);

		/**
		 * @brief Sets whether an object is drawn by offscreen passes.
		 *
		 * The object that displays a render target must be excluded from the
		 * offscreen pass that fills it: drawing it would sample the image while
		 * the pass writes it. Objects are visible offscreen by default.
		 *
		 * @param objectID The object returned by addMesh/addObject.
		 * @param visible True to draw the object in offscreen passes.
		 * @return True when the object was found.
		 */
		bool setObjectOffscreenVisible(size_t objectID, bool visible);

		/**
		 * @brief Enables or disables merging of identical meshes.
		 *
		 * Forwards to the underlying Renderer. See
		 * Renderer::setInstancingEnabled: this only controls batching of
		 * consecutive identical meshes, it is never what routes an object
		 * transform to the GPU, which happens unconditionally. The application
		 * must provide local-space geometry, and the vertex shader must consume
		 * the per-instance matrix, for merging to render correctly.
		 *
		 * @param enabled True to merge identical meshes into instanced draws.
		 */
		void setInstancingEnabled(bool enabled);

		/**
		 * @brief Checks whether identical meshes are merged into one draw.
		 *
		 * @return True when consecutive identical meshes are merged.
		 */
		[[nodiscard]] bool isInstancingEnabled() const;

		/**
		 * @brief Enables or disables indirect drawing.
		 *
		 * Forwards to the underlying Renderer. See
		 * Renderer::setIndirectDrawingEnabled for details.
		 *
		 * @param enabled True to batch draws through the indirect buffer.
		 */
		void setIndirectDrawingEnabled(bool enabled);

		/**
		 * @brief Checks whether indirect drawing is enabled.
		 *
		 * @return True when indirect drawing is enabled.
		 */
		[[nodiscard]] bool isIndirectDrawingEnabled() const;

		/**
		 * @brief Overrides face culling for every object using a material.
		 *
		 * The renderer-wide policy comes from RenderSettings::cullMode and
		 * defaults to back-face culling. This override is the escape hatch for
		 * double-sided content, such as a camera-facing quad: drawing it with
		 * CullMode::None rasterizes both faces instead of dropping one.
		 *
		 * The override is applied by material name, so it also covers objects
		 * added later with that material. It takes effect from the next
		 * recorded frame; the pipelines of every culling mode already exist.
		 *
		 * @note The override is keyed by the uploaded material ID. An object
		 * whose `addMesh` call created a shader variant of the material keeps
		 * that variant's own ID and is not affected; override the variant by
		 * its ID through Renderer::setMaterialCullMode() when that matters.
		 *
		 * @param materialName The provider material to override.
		 * @param cullMode The face-culling mode used for that material.
		 * @return True when the material was found and the override applied.
		 *
		 * @note Not to be confused with frustum and distance culling, which
		 * Renderer::setCullingEnabled() controls.
		 */
		bool setMaterialCullMode(const std::string &materialName,
								 CullMode cullMode);

		/**
		 * @brief Restores the renderer-wide face culling for a material.
		 *
		 * @param materialName The provider material whose override is removed.
		 * @return True when the material was found.
		 */
		bool clearMaterialCullMode(const std::string &materialName);

		/**
		 * @brief Get the mirrored view state.
		 * @return The current view.
		 */
		utility::graphic::ViewF getView(void) const override;

		/**
		 * @brief Measures the pixel dimensions of a given text string when
		 * rendered with a specific font.
		 * @param text The text to measure.
		 * @return A 2D vector containing the width and height of the rendered
		 * text in pixels.
		 */
		utility::graphic::SizeF
			measureText(const utility::graphic::Text &text) const override;

		/**
		 * @brief Adds a mesh to the renderer. This method takes a Mesh object,
		 * which contains the necessary information for rendering the mesh, such
		 * as the vertex data, index data, and material properties.
		 *
		 * The addMesh method is responsible for setting up the appropriate
		 * graphics pipeline, binding the necessary resources, and issuing the
		 * draw calls to render the mesh on the screen. It interacts with the
		 * Renderer and DeviceContext to ensure that the mesh is rendered
		 * correctly, taking into account factors such as the current scene,
		 * camera position, and any transformations applied to the mesh.
		 *
		 * @param mesh The Mesh object to be added to the renderer.
		 * @param materialName The name of the material to be used for rendering
		 * the mesh. This parameter allows for flexibility in specifying the
		 * material properties to be applied to the mesh during rendering.
		 * @param shader The name of the shader to be used for rendering the
		 * mesh. When it differs from the shader the material is bound to, the
		 * engine creates (once per material/shader pair) a material variant
		 * that keeps the material's textures but records with that shader's
		 * pipeline. An unknown name logs a warning and keeps the material's
		 * own shader. Every shader named here must be loaded before the
		 * Engine is constructed, because the Renderer creates one pipeline per
		 * loaded shader at construction.
		 * @return The unique identifier (size_t) of the added mesh within the
		 * renderer, which can be used for future reference or manipulation of
		 * the mesh in the renderer.
		 */
		size_t addMesh(const utility::graphic::Mesh &mesh,
					   const std::string &materialName = "default_material",
					   const std::string &shader	   = "default");

		/**
		 * @brief Creates a new renderable object.
		 * @param object The renderable object to create.
		 * @return The ID of the created object, or 0 if creation failed.
		 */
		size_t createObject(
			std::shared_ptr<utility::graphic::Renderable> object) override;

		/**
		 * @brief Updates an existing renderable object.
		 * @param object The updated renderable object.
		 * @param objectID The ID of the object to update.
		 * @return True if the update was successful, false otherwise.
		 */
		bool updateObject(std::shared_ptr<utility::graphic::Renderable> object,
						  size_t objectID) override;

		/**
		 * @brief Removes a renderable object from the engine.
		 * @param object The renderable object to remove.
		 * @param objectID The ID of the object to remove.
		 * @return True if the removal was successful, false otherwise.
		 */
		bool removeObject(std::shared_ptr<utility::graphic::Renderable> object,
						  size_t objectID) override;

		/**
		 * @brief Updates the state of the engine. This method is responsible
		 * for handling logic updates, input processing, and other non-rendering
		 * related tasks. It is typically called once per frame, allowing the
		 * engine to respond to user input, update the state of objects in the
		 * scene, and perform any necessary calculations or updates before
		 * rendering. The update method may also handle events such as
		 * collisions, physics simulations, or AI behavior, depending on the
		 * specific requirements of the application being developed with the
		 * engine.
		 *
		 * @note The Engine class is designed to be flexible and extensible,
		 * allowing for future enhancements and additions to the engine's
		 * capabilities. The current implementation focuses on establishing the
		 * core structure and functionality of the engine, with plans for
		 * further improvements and optimizations in the future.
		 */
		void update() override;

		/**
		 * @brief Clears the current rendering target.
		 *
		 * Vulkan clears the render target through the render pass clear values,
		 * so this is a no-op for the Evan engine.
		 */
		void clear(void) override;

		/**
		 * @brief Presents the composed back buffer to the screen.
		 *
		 * Delegates to the renderer's frame drawing pipeline.
		 */
		void present(void) override;

		/**
		 * @brief Renders the engine's render objects. This method is
		 * responsible for drawing the render objects registered in the engine
		 * to the screen using the renderer. It typically involves setting up
		 * the necessary graphics pipelines, binding resources, and issuing draw
		 * calls to render the objects. The render method may also handle
		 * post-processing effects, such as bloom or anti-aliasing, depending on
		 * the specific requirements of the application being developed with the
		 * engine.
		 *
		 * @note The Engine class is designed to be flexible and extensible,
		 * allowing for future enhancements and additions to the engine's
		 * capabilities. The current implementation focuses on establishing the
		 * core structure and functionality of the engine, with plans for
		 * further improvements and optimizations in the future.
		 */
		Error render();	   // For rendering the render objects.

		/**
		 * @brief Creates an offscreen color target that can be sampled.
		 *
		 * The target is independent from the swapchain and from the backend, so
		 * the same target type works on GLFW and OpenXR. Its extent is fixed;
		 * create a new target to change the resolution.
		 *
		 * The engine keeps every target it creates alive until its own
		 * destruction, after the materials that reference them have been
		 * released. Dropping the returned handle early is therefore safe.
		 *
		 * @param width Requested width, in pixels.
		 * @param height Requested height, in pixels.
		 * @return The target, or nullptr when the engine is not initialized or
		 * its resources could not be created.
		 */
		std::shared_ptr<RenderTarget> createRenderTarget(uint32_t width,
														 uint32_t height);

		/**
		 * @brief Renders the registered scene from a second view into a target.
		 *
		 * This is the second-camera entry point: the scene registered with
		 * addMesh() / createObject() is drawn from @p view into @p target
		 * instead of the swapchain. The call is synchronous and independent
		 * from render(), so an application can drive it at its own cadence
		 * (for example 10-15 Hz) while the main view keeps rendering.
		 *
		 * @param target The offscreen target to render into.
		 * @param view The view (pose, projection and viewport) to render from.
		 * @return Error::Ok on success, or a mapped error otherwise.
		 *
		 * @note Sampling the target in a material requires the material to be
		 * created with createMaterialForRenderTarget(); the target is left in
		 * the sampleable layout after every call.
		 */
		Error renderOffscreen(const std::shared_ptr<RenderTarget> &target,
							  const utility::graphic::ViewF &view);

		/**
		 * @brief Creates a material that samples a render target.
		 *
		 * The material uses @p shaderName and binds the target color image as
		 * its texture. The returned id can be passed to
		 * addMeshWithMaterial() to draw a mesh displaying the target.
		 *
		 * @param shaderName Name of the shader that consumes the texture.
		 * @param target The target whose color image is sampled.
		 * @param textureType The binding the image is exposed as (albedo by
		 * default).
		 * @param alphaMode The alpha semantics used to pick the pipeline.
		 * @return The material id, or 0 on failure.
		 *
		 * @note The material references the target resources. Destroy the
		 * material (or the engine) before the target.
		 */
		uint32_t createMaterialForRenderTarget(
			const std::string &shaderName,
			const std::shared_ptr<RenderTarget> &target,
			GPUTexture::TextureType textureType =
				GPUTexture::TextureType::Albedo,
			utility::graphic::AlphaMode alphaMode =
				utility::graphic::AlphaMode::Opaque);

		/**
		 * @brief Adds a mesh drawn with an explicit material id.
		 *
		 * Unlike addMesh(), which resolves a material by provider name, this
		 * overload takes a material id already registered on the renderer, such
		 * as the one returned by createMaterialForRenderTarget(). It is the
		 * way to draw a quad displaying an offscreen target.
		 *
		 * @param mesh The mesh to draw.
		 * @param materialID The material id to bind to the mesh.
		 * @param shader Optional pipeline label, used for diagnostics only.
		 * @return The object id, or 0 on failure.
		 */
		size_t addMeshWithMaterial(const utility::graphic::Mesh &mesh,
								   uint32_t materialID,
								   const std::string &shader = {});

		/**
		 * @brief Get the delta time from the last frame in seconds.
		 * @return Delta time in seconds.
		 */
		float getDeltaTime(void) const override;

		/**
		 * @brief Gets the renderer's frame statistics window.
		 *
		 * CPU phase timings and per-frame counters, filled while frames are
		 * drawn when EVAN_STATS is enabled; GPU pass times are included when
		 * timestamp queries are available. An application may render these
		 * values in its own debug overlay; the engine itself only emits one
		 * aggregated log record every EVAN_STATS_INTERVAL frames.
		 *
		 * @return The current frame statistics of the renderer.
		 */
		[[nodiscard]] const FrameStats &getFrameStats() const;

		/**
		 * @brief Starts a new frame-statistics window.
		 *
		 * Clears the accumulated CPU phase samples, counters and GPU pass
		 * times of the renderer while keeping the enabled/available flags.
		 * Benchmarks call it once their warm-up frames are done so the
		 * reported window only covers the measured frames.
		 */
		void resetFrameStats() noexcept;

		/**
		 * @brief Set the scissor (clip) rectangle, in framebuffer pixels.
		 *
		 * The rectangle is applied when recording each view's command buffer
		 * and clamped to the swapchain extent.
		 *
		 * @param rect The scissor rectangle to apply.
		 */
		void setScissor(const utility::graphic::ScissorRect &rect) override;

		/**
		 * @brief Clear the active scissor rectangle (restore full extent).
		 */
		void clearScissor(void) override;

		/**
		 * @brief Returns the last error recorded by the platform.
		 *
		 * Platforms record a sticky error while polling events (e.g.
		 * evan::Error::RuntimeLost when the OpenXR session is lost). Call this
		 * after pollEvents() to decide whether to tear down cleanly.
		 *
		 * @return The last normalized error recorded by the platform.
		 */
		Error getLastError() const;

		/**
		 * @brief Whether this engine can enable AR features.
		 *
		 * Returns false when there is no platform and on desktop builds,
		 * where the platform keeps its unsupported defaults. On OpenXR the
		 * platform reports the runtime capability once AR-004/AR-005 land.
		 *
		 * @return True when AR can be enabled, false otherwise.
		 */
		[[nodiscard]] bool isARSupported() const;

		/**
		 * @brief Whether AR features are currently enabled.
		 *
		 * Mirrors the last successful setAREnabled() call. A failed or
		 * unsupported request never changes this state.
		 *
		 * @return True when AR features are enabled, false otherwise.
		 */
		[[nodiscard]] bool isAREnabled() const;

		/**
		 * @brief Enables or disables AR features.
		 *
		 * The request is delegated to the platform, which owns the runtime
		 * state. Unsupported platforms (including every desktop build) refuse
		 * the request without side effects; this method never throws.
		 *
		 * @param enabled True to enable AR features, false to disable them.
		 * @return Error::Ok when the request was applied, Error::Unsupported
		 * when AR is unavailable, or another platform error on failure.
		 */
		Error setAREnabled(bool enabled);

		/**
		 * @brief Polls for events from the platform. This method is responsible
		 * for handling input events, window events, and other platform-specific
		 * events. It is typically called once per frame, allowing the engine to
		 * respond to user input, window resizing, and other events that may
		 * occur during the application's runtime. The pollEvents method
		 * interacts with the platform abstraction layer to retrieve and process
		 * events, ensuring that the engine can respond to user interactions and
		 * system events in a timely manner.
		 *
		 * @note The Engine class is designed to be flexible and extensible,
		 * allowing for future enhancements and additions to the engine's
		 * capabilities. The current implementation focuses on establishing the
		 * core structure and functionality of the engine, with plans for
		 * further improvements and optimizations in the future.
		 *
		 * @return A vector of shared pointers to Event objects representing the
		 * events that were polled from the platform. Each Event object contains
		 * information about the type of event, such as input events.
		 * The vector may contain events such as keyboard input, mouse input, or
		 * xr controller input, depending on the specific events that were
		 * polled from the platform during the current frame.
		 *
		 * see utility::event::Event for more details on the Event class and its
		 * derived classes representing specific types of events.
		 */
		void pollEvents() override;

		/**
		 * @brief Checks if the engine should capture viewport input. This
		 * method returns a boolean value indicating whether the engine is
		 * currently set to capture input events for the viewport, such as mouse
		 * movements or keyboard inputs.
		 *
		 * @return True if the engine should capture viewport input, false
		 * otherwise.
		 */
		bool shouldCaptureViewportInput(void) const
		{
			return _shouldCaptureViewportInput;
		}

		/**
		 * @brief Sets whether the engine should capture viewport input. This
		 * method allows users to enable or disable the capturing of input
		 * events for the viewport, such as mouse movements or keyboard inputs.
		 *
		 * @param shouldCapture A boolean value indicating whether the engine
		 * should capture viewport input (true) or not (false).
		 */
		void setShouldCaptureViewportInput(bool shouldCapture)
		{
			_shouldCaptureViewportInput = shouldCapture;
		}

		/**
		 * @brief Gets the configured target frame rate for the loop limiter.
		 *
		 * A value of 0 means the loop is uncapped and paced by the
		 * presentation mechanism (vsync on desktop, xrWaitFrame on OpenXR).
		 *
		 * @return The target FPS, or 0 when the limiter is disabled.
		 */
		float getTargetFps(void) const
		{
			return _targetFps;
		}

		/**
		 * @brief Sets an optional frame-rate limiter for the main loop.
		 *
		 * When set to a value greater than 0, updateDeltaTime() sleeps to
		 * prevent the loop from running faster than this rate. When set to 0
		 * (the default), no artificial limit is applied and the loop is paced
		 * by the presentation mechanism (vsync on desktop, xrWaitFrame on
		 * OpenXR).
		 *
		 * @param fps The target frame rate, or 0 to disable the limiter.
		 */
		void setTargetFps(float fps)
		{
			_targetFps = fps;
		}

		protected:
		/**
		 * The name of the engine.
		 */
		const std::string _engineName = "Evan Engine";

		/**
		 * The version of the engine as a string.
		 * This is a human-readable representation of the engine's version,
		 * typically following semantic versioning (e.g., "0.1.0").
		 * It can be used for display purposes or for logging the engine's
		 * version information.
		 */
		const std::string _engineVersion = "0.1.0";

		/**
		 * The version of the engine as a Version object.
		 * This is a structured representation of the engine's version,
		 * containing separate fields for the major, minor, and patch version
		 * numbers. The Version object allows for easier comparison and
		 * manipulation of version information, enabling features such as
		 * checking for compatibility or determining if an update is available
		 * based on version numbers.
		 */
		const std::shared_ptr<Version> _version =
			std::make_shared<Version>(0, 1, 0);

		/**
		 * A shared pointer to a DeviceContext object, which manages the Vulkan
		 * device and related resources. The DeviceContext is responsible for
		 * initializing Vulkan, selecting physical devices, creating logical
		 * devices, and managing command pools and queues.
		 */
		std::shared_ptr<DeviceContext> _deviceContext;

		/**
		 * A shared pointer to a Renderer object, which is responsible for
		 * rendering scenes. The Renderer manages graphics pipelines, descriptor
		 * sets, and other rendering resources needed to draw objects on the
		 * screen.
		 */
		std::shared_ptr<Renderer> _renderer;

		/**
		 * A shared pointer to an ASwapchainContext object, which manages the
		 * Vulkan swapchain and related resources. The ASwapchainContext is
		 * responsible for creating and managing the swapchain, handling
		 * presentation, and managing synchronization primitives related to
		 * rendering and presentation. It provides an abstraction layer for
		 * managing the swapchain, allowing the engine to handle different
		 * platforms and rendering contexts without needing to directly interact
		 * with platform-specific details of swapchain management.
		 */
		std::shared_ptr<ASwapchainContext> _swapchainContext;

		/**
		 * A shared pointer to an IPlatform object, which provides an
		 * abstraction layer for platform-specific operations. The IPlatform
		 * interface defines methods for window management, input handling, and
		 * other platform-dependent functionality, allowing the engine to be
		 * portable across different operating systems and platforms.
		 */
		std::shared_ptr<IPlatform> _platform;

		/**
		 * A shared pointer to a RessourceProvider object, which is responsible
		 * for managing and loading various resources such as fonts, materials,
		 * and textures in a graphics application. The RessourceProvider
		 * provides methods to load resources from file paths or from asset
		 * objects, and it maintains internal maps to store loaded resources for
		 * efficient retrieval. It supports loading fonts, materials, and
		 * textures, and it can handle different shader types for materials.
		 */
		std::shared_ptr<utility::RessourceProvider> _ressourceProvider;

		/**
		 * A shared pointer to a RessourceManager object, which manages the
		 * loading and synchronization of GPU resources such as materials and
		 * textures. The RessourceManager interacts with the
		 * utility::RessourceProvider to load resources from disk or other
		 * sources, and creates corresponding GPU resources using the
		 * DeviceContext. It provides methods for synchronizing resources,
		 * retrieving specific materials or textures by ID, and managing the
		 * lifecycle of GPU resources to ensure efficient memory usage and
		 * performance in the rendering process.
		 */
		std::shared_ptr<RessourceManager> _ressourceManager;

		/**
		 * @brief Offscreen targets created by this engine.
		 *
		 * The engine keeps them alive so their samplers and images are
		 * released after the materials that reference them, even when the
		 * application drops its handle first.
		 */
		std::vector<std::shared_ptr<RenderTarget>> _renderTargets;

		private:
		/**
		 * @brief AR state requested by the application for the next frame.
		 *
		 * This is a staged value, not the currently active state. It is written
		 * only by Engine::setAREnabled() and is applied at the start of
		 * Engine::render(), before the frame is recorded. That guarantees the
		 * OpenXR passthrough start/stop never happens in the middle of a frame.
		 *
		 * If the application requests several toggles before the next frame,
		 * only the latest value is kept: the flag is a coalescing request, not
		 * a queue.
		 *
		 * @see Engine::setAREnabled, _arDirty, _arEnabled
		 */
		bool _pendingAREnabled = false;

		/**
		 * @brief Whether _pendingAREnabled still needs to be applied.
		 *
		 * Set by Engine::setAREnabled(). Cleared once the platform accepts the
		 * request and _arEnabled plus the renderer transparent-background flag
		 * have been updated.
		 *
		 * If applying returns Error::NotReady (the OpenXR session is not
		 * running yet), the flag stays set and the request is retried at the
		 * next frame.
		 *
		 * This flag is only driven by the public Engine::setAREnabled() API. No
		 * action, input event, or engine-internal path may set it.
		 *
		 * @see Engine::setAREnabled, Engine::render, _pendingAREnabled
		 */
		bool _arDirty = false;

		/**
		 * @brief Last successfully applied AR state.
		 *
		 * The engine mirrors the platform state so isAREnabled() never reports
		 * a successful enable that the platform refused. AR-004/AR-005 keep the
		 * platform side of this state in sync with the OpenXR runtime.
		 */
		bool _arEnabled = false;

		/**
		 * When true, the engine copies keyboard and mouse input for movement:
		 * - Keyboard events are copied for entity movement and related actions.
		 * - Mouse movement is copied for view/camera rotation.
		 * - Event copying to UI entities is disabled.
		 *
		 * This flag is typically true when the UI does not have focus on
		 * any entity. When false, input is routed to the UI instead of the
		 * viewport.
		 */
		bool _shouldCaptureViewportInput = true;

		/**
		 * A vector of shared pointers to Event objects representing the events
		 * that have been captured for viewport input. This vector is used to
		 * store events such as keyboard input and mouse input that are relevant
		 * for controlling the camera or view in the engine. When
		 * _shouldCaptureViewportInput is true, relevant events are copied to
		 * this vector for processing in the handleViewportInput method,
		 * allowing the engine to respond to user input for camera movement and
		 * rotation while ensuring that UI entities do not receive input events
		 * when the viewport is focused.
		 */
		std::vector<std::shared_ptr<utility::event::Event>>
			_capturedViewportEvents;

		/**
		 * @brief Tracks whether the right mouse button is currently pressed.
		 *
		 * This state persists across frames to enable camera rotation when
		 * dragging with the right mouse button held down.
		 */
		bool _isRightMouseButtonPressed = false;

		/**
		 * @brief Stores the last mouse position for calculating delta movement.
		 *
		 * This is updated each frame when the right mouse button is pressed to
		 * calculate the mouse movement delta for camera rotation.
		 */
		utility::math::Vector2F _lastMousePosition { 0.0f, 0.0f };

		private:
		/**
		 * @brief Grants the optional debug renderer access to the resource
		 * manager.
		 *
		 * `DebugRenderer` uses this once, when it creates its first primitive,
		 * to check that the material's vertex shader declares the per-instance
		 * model matrix. Keeping the check behind a friend declaration avoids
		 * adding a public query to the engine; see
		 * `headers/evan/DebugRenderer.hpp` and `examples/README.md`.
		 */
		friend class DebugRenderer;

		/**
		 * @brief Handles viewport input for camera movement and rotation.
		 *
		 * This method processes movement and mouse events to control the view:
		 * - MovementEvent for WASD/Arrow/QE movement
		 * - Right mouse button + drag for rotation
		 *
		 * @param events Vector of events to process.
		 */
		void handleViewportInput(
			const std::vector<std::shared_ptr<utility::event::Event>> &events);

		/**
		 * @brief Applies a continuous movement axis to the camera.
		 * @param movementEvent The movement event to process.
		 * @param orientation Current camera orientation (used for movement
		 * direction).
		 * @param position Current camera position (modified in place).
		 * @param movementSpeed Movement speed multiplier.
		 * @param deltaTime Time elapsed since the last frame (used for smooth
		 * movement).
		 */
		void handleMovement(
			const std::shared_ptr<evan::MovementEvent> &movementEvent,
			const utility::graphic::OrientationF &orientation,
			utility::graphic::PositionF &position, float movementSpeed,
			float deltaTime);

		/**
		 * @brief Processes mouse button events for rotation state.
		 * @param mouseButtonEvent The mouse button event to process.
		 * @param isRightMouseButtonPressed Reference to right button state.
		 * @param lastMousePosition Reference to last mouse position.
		 */
		void handleMouseButtonEvent(
			const std::shared_ptr<utility::event::MouseButtonEvent>
				&mouseButtonEvent,
			bool &isRightMouseButtonPressed,
			utility::math::Vector2F &lastMousePosition);

		/**
		 * @brief Processes mouse motion events for camera rotation.
		 * @param mouseMotionEvent The mouse motion event to process.
		 * @param isRightMouseButtonPressed Current right button state.
		 * @param lastMousePosition Reference to last mouse position (updated).
		 * @param orientation Current camera orientation (modified in place).
		 * @param rotationSpeed Rotation speed multiplier.
		 */
		void handleMouseMotionEvent(
			const std::shared_ptr<utility::event::MouseMotionEvent>
				&mouseMotionEvent,
			bool isRightMouseButtonPressed,
			utility::math::Vector2F &lastMousePosition,
			utility::graphic::OrientationF &orientation, float rotationSpeed,
			float deltaTime);

		/**
		 * @brief Processes thumb stick events for camera movement and rotation.
		 *
		 * The left hand thumb stick translates the camera relative to its
		 * current orientation, while the right hand thumb stick yaws it.
		 *
		 * @param thumbStickEvent The thumb stick event to process.
		 * @param position Current camera position (modified in place).
		 * @param orientation Current camera orientation (modified in place).
		 * @param movementSpeed Movement speed multiplier.
		 * @param rotationSpeed Rotation speed multiplier.
		 * @param deltaTime Time elapsed since the last frame in seconds.
		 */
		void handleThumbStickEvent(
			const std::shared_ptr<utility::event::HandThumbStickEvent>
				&thumbStickEvent,
			utility::graphic::PositionF &position,
			utility::graphic::OrientationF &orientation, float movementSpeed,
			float rotationSpeed, float deltaTime);

		/**
		 * @brief Tracks the last frame time for delta time calculation.
		 */
		std::chrono::steady_clock::time_point _lastFrameTime;

		/**
		 * @brief Stores the delta time from the last frame in seconds.
		 */
		float _deltaTime { 0.0f };

		/**
		 * @brief Optional frame-rate limiter for the main loop.
		 *
		 * When greater than 0, updateDeltaTime() sleeps to hold the loop at
		 * this frame rate. When 0 (the default), the loop is uncapped and
		 * paced by the presentation mechanism.
		 */
		float _targetFps { 0.0f };

		/**
		 * @brief Update the delta time based on current time.
		 * Called once per frame to update the delta time value.
		 */
		void updateDeltaTime(void);
	};
}	 // namespace evan
