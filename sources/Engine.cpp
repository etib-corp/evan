/*
** ETIB PROJECT, 2026
** evan
** File description:
** Engine
*/

#include <typeindex>
#include <cmath>
#include <map>
#include <stdexcept>

#include <utility/event/quit_event.hpp>
#include <utility/event/keyboard_event.hpp>
#include <utility/event/mouse_motion_event.hpp>
#include <utility/event/mouse_button_event.hpp>
#include <utility/event/hand_thumb_stick_event.hpp>
#include <utility/event/hand_motion_event.hpp>
#include <utility/event/hand_button_event.hpp>

#include "evan/Engine.hpp"
#include "evan/PipelineCachePath.hpp"
#include "evan/RenderObject.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/matrix_decompose.hpp>

namespace
{
	/**
	 * @brief Applies a world-space view offset to a tracked pose.
	 *
	 * Matches how XrSwapchainContext applies the offset to the tracked eye
	 * poses: the offset position is added and the offset orientation is
	 * pre-multiplied onto the tracked orientation.
	 *
	 * @param pose The tracked pose to offset.
	 * @param offset The world-space offset to apply.
	 * @return The offset pose.
	 */
	utility::graphic::PoseF
		applyViewOffset(const utility::graphic::PoseF &pose,
						const utility::graphic::PoseF &offset)
	{
		const auto &position	 = pose.getPosition();
		const auto &orientation	 = pose.getOrientation();
		const auto &offsetPos	 = offset.getPosition();
		const auto &offsetOrient = offset.getOrientation();

		glm::quat baseQ(orientation.w, orientation.x, orientation.y,
						orientation.z);
		glm::quat offsetQ(offsetOrient.w, offsetOrient.x, offsetOrient.y,
						  offsetOrient.z);
		glm::quat finalQ = glm::normalize(offsetQ * baseQ);

		return utility::graphic::PoseF(
			utility::graphic::PositionF(position.getX() + offsetPos.getX(),
										position.getY() + offsetPos.getY(),
										position.getZ() + offsetPos.getZ()),
			utility::graphic::OrientationF(finalQ.x, finalQ.y, finalQ.z,
										   finalQ.w));
	}

	/**
	 * @brief Resolves the shader name backing a material, used as the pipeline
	 * layer label of the associated RenderObject.
	 *
	 * @param ressourceProvider The provider owning the material registry.
	 * @param materialID The material identifier.
	 * @return The material's shader name, or "mesh" when unknown.
	 */
	std::string resolvePipelineLayer(
		const std::shared_ptr<utility::RessourceProvider> &ressourceProvider,
		uint32_t materialID)
	{
		const auto &materials = ressourceProvider->getMaterials();
		const auto materialIt = materials.find(materialID);
		if (materialIt != materials.end() && materialIt->second) {
			return materialIt->second->getShaderName();
		}
		return "mesh";
	}
}	 // namespace

evan::Engine::Engine(
	std::shared_ptr<utility::RessourceProvider> ressourceProvider,
	std::shared_ptr<IPlatform> platform, RenderSettings settings)
	: _platform(platform)
	, _ressourceProvider(ressourceProvider)
	, _lastFrameTime(std::chrono::steady_clock::now())
	, _deltaTime(0.0f)
{
	this->getLogger().info() << "Loading text shader...";

	std::string shaderPrefix = "shaders/";

#ifdef DEV
	shaderPrefix = "shaders/debug/";
	this->getLogger().info()
		<< "Debug mode enabled. Using debug shader prefix: " << shaderPrefix;
#endif

	ressourceProvider->loadShader(shaderPrefix + "text.vert.spv",
								  shaderPrefix + "text.frag.spv");

	this->getLogger().info() << "Loading default shader...";

	ressourceProvider->loadShader(shaderPrefix + "default.vert.spv",
								  shaderPrefix + "default.frag.spv");

	this->getLogger().info() << "Loading mesh shader...";

	ressourceProvider->loadShader(shaderPrefix + "mesh.vert.spv",
								  shaderPrefix + "mesh.frag.spv");

	_deviceContext = std::make_shared<DeviceContext>(
		*platform, _ressourceProvider->getSystemInterface(),
		evan::resolvePipelineCachePath(*_ressourceProvider, *platform));

	// The sample count is baked into the render pass and the framebuffers the
	// swapchain creates, so it has to be applied before the swapchain exists.
	// setMsaaSamples() validates the request and lets the EVAN_MSAA
	// environment variable win, which is how the cost of multisampling is
	// measured without a rebuild.
	_deviceContext->setMsaaSamples(settings.msaaSamples);
	this->getLogger().info()
		<< "Rendering with " << _deviceContext->getMsaaSamples()
		<< " sample(s) per pixel.";

	_swapchainContext = platform->createSwapchainContext(*_deviceContext);

	auto deviceBackend = _deviceContext->getDeviceBackend();

	_ressourceManager =
		std::make_shared<RessourceManager>(ressourceProvider, _deviceContext);

	// Size the per-frame resources from the backend's real view/swapchain
	// count (desktop: 1, OpenXR: one per eye) instead of always allocating
	// MAX_SWAPCHAINS slots.
	const std::size_t perFrameSlotCount =
		frameSlotCount(_swapchainContext->getViewCount(),
					   _swapchainContext->getSwapchainCount());
	this->getLogger().info() << "Allocating " << perFrameSlotCount
							 << " per-frame slot(s) for the renderer.";

	_renderer = std::make_shared<Renderer>(
		_deviceContext, _swapchainContext->getRenderPass(),
		_swapchainContext->getMsaaSamples(), perFrameSlotCount,
		_ressourceManager, settings.cullMode);
	_renderer->setOpaqueSortMode(settings.opaqueSort);
	_ressourceManager->init(_renderer);
}

evan::Engine::~Engine()
{
	this->getLogger().info()
		<< "Destroying engine and cleaning up resources...";

	auto deviceBackend = _deviceContext->getDeviceBackend();
	auto device		   = deviceBackend->getDevice();

	this->getLogger().info()
		<< "Waiting for device to be idle before cleanup...";
	vkDeviceWaitIdle(device);

	_swapchainContext->destroy(device);
	// Release materials, textures and shaders before the renderer destroys the
	// descriptor pool and uniform buffers they reference. The renderer owns the
	// registered render objects and destroys their GPU meshes in its destroy().
	_ressourceManager->cleanup();
	// Materials are gone now, so no descriptor set references a target's
	// sampler or image anymore. Release the offscreen targets the engine kept
	// alive for that reason.
	_renderTargets.clear();
	_renderer->destroy(device);
	_renderer.reset();
	_ressourceManager.reset();
	_deviceContext.reset();
	this->getLogger().info()
		<< "Engine destroyed and resources cleaned up successfully.";
}

////////////////////
// Public Methods //
////////////////////

size_t evan::Engine::addMesh(const utility::graphic::Mesh &mesh,
							 const std::string &materialName,
							 const std::string &shader)
{
	auto material_id = _ressourceProvider->getMaterialID(materialName);

	// The provider binds a material to the shader named after its type; an
	// explicit shader name is honoured through a cached material variant that
	// shares the same textures but records with the requested pipeline.
	if (material_id != 0 && !shader.empty()) {
		const auto &materials = _ressourceProvider->getMaterials();
		const auto materialIt = materials.find(material_id);
		const std::string boundShader =
			materialIt != materials.end() && materialIt->second
			? materialIt->second->getShaderName()
			: std::string();

		if (boundShader != shader) {
			const uint32_t variantID =
				_ressourceManager->createMaterialVariant(material_id, shader);

			if (variantID != 0) {
				material_id = variantID;
			} else {
				this->getLogger().warning()
					<< "Shader '" << shader
					<< "' could not be bound to material '" << materialName
					<< "'; drawing with its material shader.";
			}
		}
	}

	std::map<uint32_t, utility::graphic::Mesh> rawObjects;
	rawObjects.emplace(material_id, mesh);
	std::shared_ptr<RenderObject> renderObject =
		std::make_shared<RenderObject>(_deviceContext, rawObjects, shader);
	auto objectID = _renderer->addObject(renderObject);
	_ressourceManager->sync();
	return objectID;
}

size_t evan::Engine::createObject(
	std::shared_ptr<utility::graphic::Renderable> object)
{
	if (!object || object->getMeshes().empty()) {
		this->getLogger().warning()
			<< "Attempted to create an empty renderable object. Skipping.";
		return 0;
	}

	this->getLogger().info() << "Creating renderable object with "
							 << object->getMeshes().size() << " meshes.";

	auto material_id =
		_ressourceProvider->getMaterialID(object->getMaterialName());

	std::map<uint32_t, utility::graphic::Mesh> rawObjects;
	for (const auto &mesh: object->getMeshes()) {
		rawObjects.emplace(material_id, *mesh);
	}
	std::shared_ptr<RenderObject> renderObject = std::make_shared<RenderObject>(
		_deviceContext, rawObjects,
		resolvePipelineLayer(_ressourceProvider, material_id));
	auto objectID = _renderer->addObject(renderObject);
	_ressourceManager->sync();
	return objectID;
}

bool evan::Engine::updateObject(
	std::shared_ptr<utility::graphic::Renderable> object, size_t objectID)
{
	if (!object || object->getMeshes().empty()) {
		this->getLogger().warning()
			<< "Attempted to update an empty renderable object. Skipping.";
		return false;
	}

	auto existing = _renderer->getObject(objectID);
	if (!existing) {
		this->getLogger().warning() << "Renderable object with ID " << objectID
									<< " not found. Update failed.";
		return false;
	}

	auto material_id =
		_ressourceProvider->getMaterialID(object->getMaterialName());

	std::map<uint32_t, utility::graphic::Mesh> rawObjects;
	for (const auto &mesh: object->getMeshes()) {
		rawObjects.emplace(material_id, *mesh);
	}

	if (existing->updateMeshes(rawObjects)) {
		this->getLogger().info()
			<< "Updated renderable object " << objectID << " in place.";
		_ressourceManager->sync();
		return true;
	}

	this->getLogger().info()
		<< "Renderable object " << objectID
		<< " topology changed. Rebuilding GPU resources in place.";
	std::shared_ptr<RenderObject> renderObject = std::make_shared<RenderObject>(
		_deviceContext, rawObjects,
		resolvePipelineLayer(_ressourceProvider, material_id));
	bool updated = _renderer->updateObject(renderObject, objectID);
	_ressourceManager->sync();
	return updated;
}

bool evan::Engine::removeObject(
	std::shared_ptr<utility::graphic::Renderable> object, size_t objectID)
{
	this->getLogger().info() << "Removing renderable object with ID "
							 << objectID << " from engine...";
	return _renderer->removeObject(objectID);
}

bool evan::Engine::setObjectOffscreenVisible(size_t objectID, bool visible)
{
	if (!_renderer) {
		return false;
	}
	return _renderer->setObjectOffscreenVisible(objectID, visible);
}

bool evan::Engine::setObjectTransform(size_t objectID,
									  const glm::mat4 &transform)
{
	if (!_renderer) {
		return false;
	}

	auto object = _renderer->getObject(objectID);

	if (!object) {
		this->getLogger().warning()
			<< "Cannot set the transform of unknown object " << objectID << ".";
		return false;
	}

	object->setTransform(transform);
	return true;
}

void evan::Engine::setInstancingEnabled(bool enabled)
{
	if (!_renderer) {
		this->getLogger().warning()
			<< "Cannot enable instancing: renderer not initialized.";
		return;
	}
	_renderer->setInstancingEnabled(enabled);
}

bool evan::Engine::isInstancingEnabled() const
{
	return _renderer && _renderer->isInstancingEnabled();
}

void evan::Engine::setIndirectDrawingEnabled(bool enabled)
{
	if (!_renderer) {
		this->getLogger().warning()
			<< "Cannot enable indirect drawing: renderer not initialized.";
		return;
	}
	_renderer->setIndirectDrawingEnabled(enabled);
}

bool evan::Engine::isIndirectDrawingEnabled() const
{
	return _renderer && _renderer->isIndirectDrawingEnabled();
}

bool evan::Engine::setMaterialCullMode(const std::string &materialName,
									   CullMode cullMode)
{
	if (!_renderer) {
		this->getLogger().warning()
			<< "Cannot set face culling: renderer not initialized.";
		return false;
	}

	const uint32_t materialID = _ressourceProvider->getMaterialID(materialName);
	if (materialID == 0) {
		this->getLogger().warning() << "Cannot set face culling: material '"
									<< materialName << "' not found.";
		return false;
	}

	_renderer->setMaterialCullMode(materialID, cullMode);
	return true;
}

bool evan::Engine::clearMaterialCullMode(const std::string &materialName)
{
	if (!_renderer) {
		this->getLogger().warning()
			<< "Cannot clear face culling: renderer not initialized.";
		return false;
	}

	const uint32_t materialID = _ressourceProvider->getMaterialID(materialName);
	if (materialID == 0) {
		this->getLogger().warning() << "Cannot clear face culling: material '"
									<< materialName << "' not found.";
		return false;
	}

	_renderer->clearMaterialCullMode(materialID);
	return true;
}

utility::graphic::ViewF evan::Engine::getView(void) const
{
	const std::size_t viewCount = _swapchainContext->getViewCount();

	if (viewCount == 0) {
		throw std::runtime_error("No views available in swapchain context");
	}

	if (viewCount == 1) {
		return _swapchainContext->getView(0);
	}

	const auto leftView	 = _swapchainContext->getView(0);
	const auto rightView = _swapchainContext->getView(1);

	const auto &leftPose  = leftView.getPose();
	const auto &rightPose = rightView.getPose();

	utility::graphic::PositionF centerPosition(
		(leftPose.getPosition().getX() + rightPose.getPosition().getX()) * 0.5f,
		(leftPose.getPosition().getY() + rightPose.getPosition().getY()) * 0.5f,
		(leftPose.getPosition().getZ() + rightPose.getPosition().getZ())
			* 0.5f);

	glm::quat leftQ(leftPose.getOrientation().w, leftPose.getOrientation().x,
					leftPose.getOrientation().y, leftPose.getOrientation().z);

	glm::quat rightQ(rightPose.getOrientation().w, rightPose.getOrientation().x,
					 rightPose.getOrientation().y,
					 rightPose.getOrientation().z);

	glm::quat centerQ = glm::normalize(glm::slerp(leftQ, rightQ, 0.5f));

	utility::graphic::OrientationF centerOrientation(centerQ.x, centerQ.y,
													 centerQ.z, centerQ.w);

	utility::graphic::PoseF centerPose(centerPosition, centerOrientation);

	return utility::graphic::ViewF(
		centerPose, leftView.getFieldOfView(), leftView.getViewportSize(),
		leftView.getNearPlane(), leftView.getFarPlane());
}

void evan::Engine::update()
{
	updateDeltaTime();
	this->getLogger().info() << "Updating engine state...";

	// Handle viewport input if capture is enabled
	if (shouldCaptureViewportInput()) {
		handleViewportInput(_capturedViewportEvents);
		_capturedViewportEvents.clear();
	}
}

void evan::Engine::clear()
{
	// Vulkan clears the render target through the render pass clear values,
	// so there is nothing to do here.
}

void evan::Engine::present()
{
	render();
}

utility::graphic::SizeF
	evan::Engine::measureText(const utility::graphic::Text &text) const
{
	return text.getTextDimensions();
}

evan::Error evan::Engine::render()
{
	this->getLogger().info() << "Starting render process...";

	if (_arDirty) {
		const Error result = _platform->setAREnabled(_pendingAREnabled);

		if (result == Error::Ok) {
			_arEnabled = _pendingAREnabled;
			_arDirty   = false;
			if (_renderer != nullptr) {
				_renderer->setTransparentBackground(_arEnabled);
			}
			this->getLogger().info()
				<< "AR toggle applied: " << (_arEnabled ? "on" : "off");
		} else if (result == Error::NotReady) {
			// Session not running yet: keep the request and retry next frame.
		} else {
			_arDirty = false;
			this->getLogger().warning()
				<< "AR toggle failed at the frame boundary.";
		}
	}

	return _renderer->drawFrame(*_deviceContext, *_swapchainContext);
}

std::shared_ptr<evan::RenderTarget>
	evan::Engine::createRenderTarget(uint32_t width, uint32_t height)
{
	if (!_renderer) {
		this->getLogger().warning()
			<< "Cannot create a render target before the renderer exists.";
		return nullptr;
	}

	auto target = _renderer->createRenderTarget(width, height);
	if (target) {
		_renderTargets.push_back(target);
	}
	return target;
}

evan::Error
	evan::Engine::renderOffscreen(const std::shared_ptr<RenderTarget> &target,
								  const utility::graphic::ViewF &view)
{
	if (!_renderer || !_deviceContext) {
		return Error::RuntimeError;
	}
	if (!target) {
		this->getLogger().warning()
			<< "Cannot render offscreen into a null target.";
		return Error::RuntimeError;
	}
	return _renderer->drawOffscreen(*_deviceContext, *target, view);
}

uint32_t evan::Engine::createMaterialForRenderTarget(
	const std::string &shaderName, const std::shared_ptr<RenderTarget> &target,
	GPUTexture::TextureType textureType, utility::graphic::AlphaMode alphaMode)
{
	if (!_ressourceManager || !_deviceContext) {
		return 0;
	}
	if (!target || !target->isValid()) {
		this->getLogger().warning()
			<< "Cannot create a material for an invalid render target.";
		return 0;
	}

	auto texture = std::make_shared<GPUTexture>(_deviceContext, textureType,
												target->getColorView(),
												target->getSampler());
	return _ressourceManager->createMaterialFromTexture(shaderName, texture,
														alphaMode);
}

size_t evan::Engine::addMeshWithMaterial(const utility::graphic::Mesh &mesh,
										 uint32_t materialID,
										 const std::string &shader)
{
	if (!_renderer || !_ressourceManager || materialID == 0) {
		return 0;
	}
	if (!_ressourceManager->getMaterial(materialID)) {
		this->getLogger().warning()
			<< "Cannot add a mesh with unknown material id " << materialID
			<< ".";
		return 0;
	}

	std::map<uint32_t, utility::graphic::Mesh> rawObjects;
	rawObjects.emplace(materialID, mesh);
	std::shared_ptr<RenderObject> renderObject =
		std::make_shared<RenderObject>(_deviceContext, rawObjects, shader);
	auto objectID = _renderer->addObject(renderObject);
	_ressourceManager->sync();
	return objectID;
}

evan::Error evan::Engine::getLastError() const
{
	return _platform->getLastError();
}

bool evan::Engine::isARSupported() const
{
	return _platform != nullptr && _platform->isARSupported();
}

bool evan::Engine::isAREnabled() const
{
	return _platform != nullptr && _platform->isAREnabled();
}

evan::Error evan::Engine::setAREnabled(bool enabled)
{
	if (_platform == nullptr) {
		return Error::Unsupported;
	}

	// The platform is the source of truth: desktop builds and runtimes
	// without AR support refuse the request here without side effects. A
	// disable request is still accepted when AR was enabled before the
	// capability disappeared, so the subsystem can be stopped cleanly.
	if (!_platform->isARSupported() && (enabled || !_arEnabled)) {
		return Error::Unsupported;
	}

	_pendingAREnabled = enabled;
	_arDirty		  = true;
	this->getLogger().info()
		<< "AR toggle queued: " << (enabled ? "on" : "off");
	return Error::Ok;
}

void evan::Engine::pollEvents()
{
	this->getLogger().info() << "Polling events from platform...";

	utility::event::QuitEvent::Factory quitEventFactory;
	auto events = _platform->pollEvents(*_deviceContext->getDeviceBackend());

	// The view offset moves the viewer without moving the raw tracking
	// space, so tracked hands must be offset by the same amount to stay
	// attached to the virtual body (and keep the debug ray aligned with the
	// hand).
	const auto &viewOffset = _swapchainContext->getViewOffset();
	for (auto &event: events) {
		if (auto handMotionEvent =
				std::dynamic_pointer_cast<utility::event::HandMotionEvent>(
					event)) {
			handMotionEvent->setAim(
				applyViewOffset(handMotionEvent->getAim(), viewOffset));
			handMotionEvent->setGrip(
				applyViewOffset(handMotionEvent->getGrip(), viewOffset));
		}
		if (auto thumbStickEvent =
				std::dynamic_pointer_cast<utility::event::HandThumbStickEvent>(
					event)) {
			thumbStickEvent->setAim(
				applyViewOffset(thumbStickEvent->getAim(), viewOffset));
			thumbStickEvent->setGrip(
				applyViewOffset(thumbStickEvent->getGrip(), viewOffset));
		}
		if (auto handButtonEvent =
				std::dynamic_pointer_cast<utility::event::HandButtonEvent>(
					event)) {
			handButtonEvent->setAim(
				applyViewOffset(handButtonEvent->getAim(), viewOffset));
			handButtonEvent->setGrip(
				applyViewOffset(handButtonEvent->getGrip(), viewOffset));
		}
	}

	if (_platform->shouldClose())
		events.emplace_back(quitEventFactory.create());

	if (shouldCaptureViewportInput()) {
		this->getLogger().info()
			<< "Captured " << events.size() << " events for viewport input.";
		_capturedViewportEvents.insert(_capturedViewportEvents.end(),
									   events.begin(), events.end());

	} else {
		this->getLogger().info()
			<< "Captured " << events.size()
			<< " events, but viewport input capture is disabled.";
	}

	auto &callback = getEventCallback();
	if (!callback) {
		this->getLogger().warning()
			<< "No event callback set, skipping event dispatch.";
		return;
	}
	for (auto &event: events) {
		callback(event);
	}
}

void evan::Engine::handleViewportInput(
	const std::vector<std::shared_ptr<utility::event::Event>> &events)
{
	auto currentView = getView();
	auto position	 = currentView.getPose().getPosition();
	auto orientation = currentView.getPose().getOrientation();

	bool isRightMouseButtonPressed = _isRightMouseButtonPressed;
	auto lastMousePosition		   = _lastMousePosition;

	for (const auto &event: events) {
		if (auto keyboardEvent =
				std::dynamic_pointer_cast<utility::event::KeyboardEvent>(
					event)) {
			handleKeyboardMovement(keyboardEvent, orientation, position, 100.0f,
								   _deltaTime);
			continue;
		}

		if (auto mouseButtonEvent =
				std::dynamic_pointer_cast<utility::event::MouseButtonEvent>(
					event)) {
			handleMouseButtonEvent(mouseButtonEvent, isRightMouseButtonPressed,
								   lastMousePosition);
			continue;
		}

		if (auto mouseMotionEvent =
				std::dynamic_pointer_cast<utility::event::MouseMotionEvent>(
					event)) {
			handleMouseMotionEvent(mouseMotionEvent, isRightMouseButtonPressed,
								   lastMousePosition, orientation, 0.1f,
								   _deltaTime);
			continue;
		}

		if (auto thumbStickEvent =
				std::dynamic_pointer_cast<utility::event::HandThumbStickEvent>(
					event)) {
			handleThumbStickEvent(thumbStickEvent, position, orientation, 10.0f,
								  0.1f, _deltaTime);
			continue;
		}
	}

	_isRightMouseButtonPressed = isRightMouseButtonPressed;
	_lastMousePosition		   = lastMousePosition;

	utility::graphic::PoseF updatedPose(position, orientation);

	for (size_t i = 0; i < _swapchainContext->getViewCount(); ++i) {
		auto view = _swapchainContext->getView(i);
		utility::graphic::ViewF updatedView(
			updatedPose, view.getFieldOfView(), view.getViewportSize(),
			view.getNearPlane(), view.getFarPlane());
		_swapchainContext->setView(i, updatedView);
	}
}

void evan::Engine::handleKeyboardMovement(
	const std::shared_ptr<utility::event::KeyboardEvent> &keyboardEvent,
	const utility::graphic::OrientationF &orientation,
	utility::graphic::PositionF &position, float movementSpeed, float deltaTime)
{
	if (!keyboardEvent->getIsDownEvent())
		return;

	auto keycode = keyboardEvent->getKeycode();
	glm::quat q(orientation.w, orientation.x, orientation.y, orientation.z);

	glm::vec3 forward = glm::normalize(q * glm::vec3(0.0f, 0.0f, -1.0f));
	glm::vec3 right	  = glm::normalize(q * glm::vec3(1.0f, 0.0f, 0.0f));
	glm::vec3 up	  = glm::normalize(q * glm::vec3(0.0f, 1.0f, 0.0f));

	glm::vec3 movement(0.0f);

	switch (keycode) {
		case utility::event::KeyboardEvent::KeyCode::W:
		case utility::event::KeyboardEvent::KeyCode::Up:
			movement = forward;
			break;
		case utility::event::KeyboardEvent::KeyCode::S:
		case utility::event::KeyboardEvent::KeyCode::Down:
			movement = -forward;
			break;
		case utility::event::KeyboardEvent::KeyCode::A:
		case utility::event::KeyboardEvent::KeyCode::Left:
			movement = -right;
			break;
		case utility::event::KeyboardEvent::KeyCode::D:
		case utility::event::KeyboardEvent::KeyCode::Right:
			movement = right;
			break;
		case utility::event::KeyboardEvent::KeyCode::Q:
			movement = -up;
			break;
		case utility::event::KeyboardEvent::KeyCode::E:
			movement = up;
			break;
		default:
			return;
	}

	movement *= movementSpeed * deltaTime;

	position = utility::graphic::PositionF(position.getX() + movement.x,
										   position.getY() + movement.y,
										   position.getZ() + movement.z);
}

void evan::Engine::handleMouseButtonEvent(
	const std::shared_ptr<utility::event::MouseButtonEvent> &mouseButtonEvent,
	bool &isRightMouseButtonPressed, utility::math::Vector2F &lastMousePosition)
{
	if (mouseButtonEvent->getButton()
		== utility::event::MouseButtonEvent::Button::Right) {
		isRightMouseButtonPressed = mouseButtonEvent->isButtonPressed();
		if (isRightMouseButtonPressed) {
			lastMousePosition = mouseButtonEvent->getPosition();
		}
	}
}

void evan::Engine::handleMouseMotionEvent(
	const std::shared_ptr<utility::event::MouseMotionEvent> &mouseMotionEvent,
	bool isRightMouseButtonPressed, utility::math::Vector2F &lastMousePosition,
	utility::graphic::OrientationF &orientation, float rotationSpeed,
	float deltaTime)
{
	auto currentPosition = mouseMotionEvent->getPosition();

	if (!isRightMouseButtonPressed) {
		return;
	}

	auto deltaX = static_cast<float>(static_cast<int>(currentPosition.x)
									 - static_cast<int>(lastMousePosition.x));
	auto deltaY = static_cast<float>(static_cast<int>(currentPosition.y)
									 - static_cast<int>(lastMousePosition.y));

	// Create rotation from mouse delta
	glm::quat currentQuat(orientation.w, orientation.x, orientation.y,
						  orientation.z);

	// Rotate around Y axis (yaw) for horizontal movement
	glm::quat yawRotation = glm::angleAxis(deltaX * rotationSpeed * deltaTime,
										   glm::vec3(0.0f, 1.0f, 0.0f));

	// Rotate around X axis (pitch) for vertical movement
	glm::quat pitchRotation = glm::angleAxis(deltaY * rotationSpeed * deltaTime,
											 glm::vec3(1.0f, 0.0f, 0.0f));

	glm::quat newOrientation = yawRotation * pitchRotation * currentQuat;
	newOrientation			 = glm::normalize(newOrientation);

	orientation = utility::graphic::OrientationF(
		newOrientation.x, newOrientation.y, newOrientation.z, newOrientation.w);

	lastMousePosition = currentPosition;
}

void evan::Engine::handleThumbStickEvent(
	const std::shared_ptr<utility::event::HandThumbStickEvent> &thumbStickEvent,
	utility::graphic::PositionF &position,
	utility::graphic::OrientationF &orientation, float movementSpeed,
	float rotationSpeed, float deltaTime)
{
	constexpr float deadZone = 0.15f;

	const float axisX = thumbStickEvent->getX();
	const float axisY = thumbStickEvent->getY();

	if (std::abs(axisX) < deadZone && std::abs(axisY) < deadZone) {
		return;
	}

	glm::quat q(orientation.w, orientation.x, orientation.y, orientation.z);

	switch (thumbStickEvent->getHandType()) {
		case utility::event::HandEvent::HandType::Left: {
			glm::vec3 forward =
				glm::normalize(q * glm::vec3(0.0f, 0.0f, -1.0f));
			glm::vec3 right = glm::normalize(q * glm::vec3(1.0f, 0.0f, 0.0f));

			glm::vec3 movement =
				(forward * axisY + right * axisX) * movementSpeed * deltaTime;

			position = utility::graphic::PositionF(
				position.getX() + movement.x, position.getY() + movement.y,
				position.getZ() + movement.z);
			break;
		}
		case utility::event::HandEvent::HandType::Right: {
			glm::quat yawRotation = glm::angleAxis(
				axisX * rotationSpeed * deltaTime, glm::vec3(0.0f, 1.0f, 0.0f));

			glm::quat newOrientation = glm::normalize(yawRotation * q);

			orientation = utility::graphic::OrientationF(
				newOrientation.x, newOrientation.y, newOrientation.z,
				newOrientation.w);
			break;
		}
		default:
			break;
	}
}

void evan::Engine::updateDeltaTime(void)
{
	auto currentTime = std::chrono::steady_clock::now();
	auto elapsed	 = currentTime - _lastFrameTime;

	if (_targetFps > 0.0f) {
		const auto targetFrameTime =
			std::chrono::duration<float>(1.0f / _targetFps);
		if (elapsed < targetFrameTime) {
			std::this_thread::sleep_for(targetFrameTime - elapsed);
			currentTime = std::chrono::steady_clock::now();
			elapsed		= currentTime - _lastFrameTime;
		}
	}

	_deltaTime	   = std::chrono::duration<float>(elapsed).count();
	_lastFrameTime = currentTime;
}

float evan::Engine::getDeltaTime(void) const
{
	return _deltaTime;
}

const evan::FrameStats &evan::Engine::getFrameStats() const
{
	return _renderer->getStats();
}

void evan::Engine::resetFrameStats() noexcept
{
	if (_renderer) {
		_renderer->resetStats();
	}
}

void evan::Engine::setScissor(const utility::graphic::ScissorRect &rect)
{
	if (_renderer) {
		_renderer->setScissor(rect);
	}
}

void evan::Engine::clearScissor(void)
{
	if (_renderer) {
		_renderer->clearScissor();
	}
}