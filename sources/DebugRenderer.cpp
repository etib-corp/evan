/*
** ETIB PROJECT, 2026
** evan
** File description:
** DebugRenderer
*/

#include "evan/DebugRenderer.hpp"

#include "evan/DebugGeometry.hpp"
#include "evan/GPUMaterial.hpp"
#include "evan/GPUShader.hpp"
#include "evan/RessourceManager.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <stdexcept>
#include <utility>

namespace
{
	const utility::graphic::Color32Bit kDefaultRayColor { 0, 255, 0, 255 };
}	 // namespace

evan::DebugRenderer::DebugRenderer(Engine &engine)
	: _engine(engine)
{
	_channelStyle.color = kDefaultRayColor;
}

evan::DebugRenderer::~DebugRenderer()
{
	clear();
}

void evan::DebugRenderer::setEnabled(bool enabled)
{
	if (_enabled == enabled) {
		return;
	}

	_enabled = enabled;

	if (enabled) {
		for (auto &entry: _primitives) {
			(void)ensureObject(entry.second);
		}
		return;
	}

	for (auto &entry: _primitives) {
		releaseObject(entry.second);
	}
}

bool evan::DebugRenderer::isEnabled() const noexcept
{
	return _enabled;
}

std::size_t evan::DebugRenderer::primitiveCount() const noexcept
{
	return _primitives.size();
}

void evan::DebugRenderer::onEvent(
	const std::shared_ptr<utility::event::Event> &event)
{
	if (!_enabled || !event) {
		return;
	}

	if (const auto mouseMotionEvent =
			std::dynamic_pointer_cast<utility::event::MouseMotionEvent>(
				event)) {
		setCursorPosition(mouseMotionEvent->getPosition());
		return;
	}

	const auto handMotionEvent =
		std::dynamic_pointer_cast<utility::event::HandMotionEvent>(event);
	if (!handMotionEvent) {
		return;
	}

	RayChannel channel = RayChannel::Cursor;
	switch (handMotionEvent->getHandType()) {
		case utility::event::HandEvent::HandType::Left:
			channel = RayChannel::LeftHand;
			break;
		case utility::event::HandEvent::HandType::Right:
			channel = RayChannel::RightHand;
			break;
		default:
			return;
	}

	const auto aim = handMotionEvent->getAim();

	utility::graphic::RayF ray;
	ray.setOrigin(aim.getPosition());

	try {
		ray.setDirection(aim.getOrientation().getForward());
	} catch (const std::invalid_argument &exception) {
		this->getLogger().warning()
			<< "Cannot draw the hand ray: " << exception.what();
		return;
	}

	setHandRay(channel, ray);
}

void evan::DebugRenderer::setCursorPosition(
	const utility::math::Vector2F &position)
{
	_cursorPosition = position;
}

void evan::DebugRenderer::setHandRay(RayChannel channel,
									 const utility::graphic::RayF &ray)
{
	if (!_enabled || channel == RayChannel::Cursor) {
		return;
	}

	PrimitiveId &primitive = channelPrimitive(channel);

	if (primitive == kInvalidPrimitive) {
		primitive = createPrimitive(Shape::Ray, _channelStyle.color);
	}

	if (primitive == kInvalidPrimitive) {
		return;
	}

	applyRay(primitive, ray, _channelStyle.radius, _channelStyle.length);
}

void evan::DebugRenderer::beginFrame(const utility::graphic::ViewF &view)
{
	if (!_enabled) {
		return;
	}

	if (!_cursorPosition.has_value()) {
		return;
	}

	utility::graphic::RayF ray;

	try {
		ray = view.viewPointToRay(*_cursorPosition);
	} catch (const std::out_of_range &exception) {
		if (!_cursorOutsideViewport) {
			this->getLogger().warning()
				<< "Cannot draw the cursor ray: " << exception.what();
			_cursorOutsideViewport = true;
		}
		return;
	}

	_cursorOutsideViewport = false;

	PrimitiveId &primitive = channelPrimitive(RayChannel::Cursor);

	if (primitive == kInvalidPrimitive) {
		primitive = createPrimitive(Shape::Ray, _channelStyle.color);
	}

	if (primitive == kInvalidPrimitive) {
		return;
	}

	applyRay(primitive, ray, _channelStyle.radius, _channelStyle.length);
}

void evan::DebugRenderer::endFrame()
{
	// Phase 1 has no frame-scoped primitives: persistent rays are retargeted
	// and everything created through draw* lives until destroyPrimitive() or
	// clear(). A transient pool can be added here without changing the API.
}

evan::DebugRenderer::PrimitiveId
	evan::DebugRenderer::drawRay(const utility::graphic::RayF &ray)
{
	return drawRay(ray, Style {});
}

evan::DebugRenderer::PrimitiveId
	evan::DebugRenderer::drawRay(const utility::graphic::RayF &ray,
								 const Style &style)
{
	if (!_enabled) {
		return kInvalidPrimitive;
	}

	const auto transform = rayTransform(ray, style.radius, style.length);

	if (!transform) {
		this->getLogger().warning()
			<< "Cannot draw the ray: degenerate origin, direction or size.";
		return kInvalidPrimitive;
	}

	const PrimitiveId id = createPrimitive(Shape::Ray, style.color);

	if (id == kInvalidPrimitive) {
		return kInvalidPrimitive;
	}

	applyTransform(id, *transform);

	return id;
}

evan::DebugRenderer::PrimitiveId
	evan::DebugRenderer::drawLine(const utility::math::Vector3F &from,
								  const utility::math::Vector3F &to)
{
	return drawLine(from, to, Style {});
}

evan::DebugRenderer::PrimitiveId
	evan::DebugRenderer::drawLine(const utility::math::Vector3F &from,
								  const utility::math::Vector3F &to,
								  const Style &style)
{
	if (!_enabled) {
		return kInvalidPrimitive;
	}

	const auto transform = lineTransform(from, to, style.radius);

	if (!transform) {
		this->getLogger().warning()
			<< "Cannot draw the line: degenerate endpoints or radius.";
		return kInvalidPrimitive;
	}

	const PrimitiveId id = createPrimitive(Shape::Ray, style.color);

	if (id == kInvalidPrimitive) {
		return kInvalidPrimitive;
	}

	applyTransform(id, *transform);

	return id;
}

evan::DebugRenderer::PrimitiveId
	evan::DebugRenderer::drawBox(const utility::math::Vector3F &center,
								 const utility::math::Vector3F &halfExtents,
								 const utility::graphic::Color32Bit &color)
{
	if (!_enabled) {
		return kInvalidPrimitive;
	}

	const auto transform = boxTransform(center, halfExtents);

	if (!transform) {
		this->getLogger().warning()
			<< "Cannot draw the box: degenerate half extents.";
		return kInvalidPrimitive;
	}

	const PrimitiveId id = createPrimitive(Shape::Box, color);

	if (id == kInvalidPrimitive) {
		return kInvalidPrimitive;
	}

	applyTransform(id, *transform);

	return id;
}

void evan::DebugRenderer::destroyPrimitive(PrimitiveId id)
{
	const auto it = _primitives.find(id);

	if (it == _primitives.end()) {
		return;
	}

	releaseObject(it->second);
	_primitives.erase(it);

	for (auto &primitive: _channels) {
		if (primitive == id) {
			primitive = kInvalidPrimitive;
		}
	}
}

void evan::DebugRenderer::clear()
{
	for (auto &entry: _primitives) {
		releaseObject(entry.second);
	}

	_primitives.clear();

	_channels.fill(kInvalidPrimitive);
}

evan::DebugRenderer::PrimitiveId evan::DebugRenderer::createPrimitive(
	Shape shape, const utility::graphic::Color32Bit &color)
{
	if (!validatePipelineOnce()) {
		return kInvalidPrimitive;
	}

	Primitive primitive;
	primitive.shape = shape;
	primitive.color = color;

	if (!ensureObject(primitive)) {
		return kInvalidPrimitive;
	}

	const PrimitiveId id = _nextPrimitiveId++;

	_primitives.emplace(id, primitive);

	return id;
}

void evan::DebugRenderer::applyRay(PrimitiveId id,
								   const utility::graphic::RayF &ray,
								   float radius, float length)
{
	const auto transform = rayTransform(ray, radius, length);

	if (!transform) {
		this->getLogger().warning()
			<< "Cannot retarget the debug ray: degenerate origin, direction "
			   "or size.";
		return;
	}

	applyTransform(id, *transform);
}

void evan::DebugRenderer::applyTransform(PrimitiveId id,
										 const glm::mat4 &transform)
{
	const auto it = _primitives.find(id);

	if (it == _primitives.end()) {
		return;
	}

	it->second.transform = transform;

	if (it->second.objectID == 0) {
		return;
	}

	if (!_engine.setObjectTransform(it->second.objectID, transform)) {
		this->getLogger().warning()
			<< "Cannot move the debug primitive: the engine no longer knows "
			   "its object.";
	}
}

bool evan::DebugRenderer::ensureObject(Primitive &primitive)
{
	if (primitive.objectID != 0) {
		return true;
	}

	const std::size_t objectID = _engine.addMesh(
		meshFor(primitive.shape, primitive.color), "mesh_material", "mesh");

	if (objectID == 0) {
		this->getLogger().error()
			<< "Cannot create the debug primitive: the engine rejected the "
			   "mesh.";
		return false;
	}

	primitive.objectID = objectID;

	if (!_engine.setObjectTransform(objectID, primitive.transform)) {
		this->getLogger().warning()
			<< "Cannot place the debug primitive: the engine no longer knows "
			   "its object.";
	}

	return true;
}

void evan::DebugRenderer::releaseObject(Primitive &primitive)
{
	if (primitive.objectID == 0) {
		return;
	}

	_engine.removeObject(nullptr, primitive.objectID);
	primitive.objectID = 0;
}

const utility::graphic::Mesh &
	evan::DebugRenderer::meshFor(Shape shape,
								 const utility::graphic::Color32Bit &color)
{
	const auto key = std::make_pair(shape, colorKey(color));
	const auto it  = _meshCache.find(key);

	if (it != _meshCache.end()) {
		return it->second;
	}

	const auto inserted = _meshCache.emplace(
		key,
		shape == Shape::Ray ? makeUnitRayMesh(color) : makeUnitBoxMesh(color));

	return inserted.first->second;
}

evan::DebugRenderer::PrimitiveId &
	evan::DebugRenderer::channelPrimitive(RayChannel channel) noexcept
{
	return _channels[static_cast<std::size_t>(channel)];
}

bool evan::DebugRenderer::validatePipelineOnce()
{
	if (_pipelineChecked) {
		return _pipelineUsable;
	}

	_pipelineChecked = true;

	// getMaterialID() registers the built-in material on first use, so it has
	// to run before sync() for the material to be synchronized below. A
	// missing texture asset throws here; the debug renderer must not turn
	// that into a frame-loop failure.
	std::uint32_t materialID = 0;

	try {
		materialID = _engine._ressourceProvider->getMaterialID("mesh_material");
	} catch (const std::exception &exception) {
		this->getLogger().error()
			<< "Cannot create the debug pipeline: " << exception.what();
		return false;
	}

	if (materialID == 0) {
		this->getLogger().error()
			<< "Cannot validate the debug pipeline: no 'mesh_material'.";
		return false;
	}

	// Pick up shaders or materials that an application registered after the
	// engine was constructed.
	_engine._ressourceManager->sync();

	const auto material = _engine._ressourceManager->getMaterial(materialID);

	if (!material) {
		this->getLogger().error()
			<< "Cannot validate the debug pipeline: the material is not "
			   "synchronized.";
		return false;
	}

	const auto shader =
		_engine._ressourceManager->getShader(material->getShaderID());

	if (!shader) {
		this->getLogger().error()
			<< "Cannot validate the debug pipeline: its shader is not "
			   "synchronized.";
		return false;
	}

	_pipelineUsable = true;

	if (!shader->declaresInstanceInputs()) {
		this->getLogger().error()
			<< "The debug pipeline shader does not declare the per-instance "
			   "model matrix; debug primitives will stay at the origin.";
		return true;
	}

	this->getLogger().debug()
		<< "Debug pipeline validated: instance transforms are supported.";

	return true;
}

std::uint32_t evan::DebugRenderer::colorKey(
	const utility::graphic::Color32Bit &color) noexcept
{
	return (static_cast<std::uint32_t>(color.getRed()) << 24)
		| (static_cast<std::uint32_t>(color.getGreen()) << 16)
		| (static_cast<std::uint32_t>(color.getBlue()) << 8)
		| static_cast<std::uint32_t>(color.getAlpha());
}
