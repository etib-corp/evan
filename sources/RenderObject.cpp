/*
** ETIB PROJECT, 2026
** xider
** File description:
** RenderObject
*/

#include "evan/RenderObject.hpp"

#include <utility>

evan::RenderObject::RenderObject(
	std::shared_ptr<DeviceContext> deviceContext,
	const std::map<uint32_t, utility::graphic::Mesh> &rawObjects,
	const std::string &pipelineLayer)
	: _deviceContext(std::move(deviceContext))
	, _pipelineLayer(pipelineLayer)
{
	this->getLogger().info()
		<< "Creating RenderObject with pipeline layer: " << pipelineLayer;

	this->getLogger().info()
		<< "Processing raw mesh data to create GPU meshes...";
	for (const auto &[id, mesh]: rawObjects) {
		this->getLogger().info()
			<< "Processing mesh with ID: " << id
			<< " and vertex count: " << mesh.getVertices().size()
			<< " and index count: " << mesh.getIndices().size();
		std::vector<GPUVertex> gpuVertices;

		this->getLogger().info()
			<< "Converting vertices to GPUVertex format...";
		for (const auto &vertex: mesh.getVertices()) {
			this->getLogger().info() << "Converting vertex with position: ("
					+ std::to_string(vertex.getPosition().getX()) + ", "
					+ std::to_string(vertex.getPosition().getY()) + ", "
					+ std::to_string(vertex.getPosition().getZ())
					+ ") and normal: (" + std::to_string(vertex.getNormal().x)
					+ ", " + std::to_string(vertex.getNormal().y) + ", "
					+ std::to_string(vertex.getNormal().z) + ") and texCoord: ("
					+ std::to_string(vertex.getTextureCoordinates().x) + ", "
					+ std::to_string(vertex.getTextureCoordinates().y) + ")"
					+ " and color: ("
					+ std::to_string(vertex.getColor().getRed()) + ", "
					+ std::to_string(vertex.getColor().getGreen()) + ", "
					+ std::to_string(vertex.getColor().getBlue()) + ", "
					+ std::to_string(vertex.getColor().getAlpha()) + ")";
			GPUVertex gpuVertex = GPUVertex::createFromVertex(vertex);
			gpuVertices.push_back(gpuVertex);
		}

		this->getLogger().info() << "Creating GPUMesh for mesh ID: " << id;

		// Objects built from the same content share one GPUMesh (and thus
		// one vertex and index buffer) instead of uploading the geometry
		// again; the renderer can then merge their draws.
		_meshes.emplace_back(_deviceContext->getGeometryCache().acquire(
			_deviceContext, std::move(gpuVertices), mesh.getIndices(), id));
	}
	this->getLogger().info()
		<< "All meshes processed and GPU meshes created successfully.";
}

evan::RenderObject::~RenderObject()
{
	this->getLogger().info()
		<< "Destroying RenderObject with pipeline layer: " << _pipelineLayer;
}

////////////////////
// Public methods //
////////////////////

void evan::RenderObject::destroy(VkDevice device)
{
	this->getLogger().info()
		<< "Destroying RenderObject resources for pipeline layer: "
		<< _pipelineLayer;
	for (const auto &mesh: _meshes) {
		mesh->destroy(device);
	}
}

void evan::RenderObject::setTransform(const glm::mat4 &transform)
{
	_transform = transform;
	for (const auto &mesh: _meshes) {
		mesh->setTransform(transform);
	}
}

const glm::mat4 &evan::RenderObject::getTransform() const
{
	return _transform;
}

bool evan::RenderObject::updateMeshes(
	const std::map<uint32_t, utility::graphic::Mesh> &rawObjects)
{
	if (rawObjects.size() != _meshes.size()) {
		this->getLogger().info()
			<< "Mesh count changed (" << _meshes.size() << " -> "
			<< rawObjects.size() << "). Rebuild required.";
		return false;
	}

	auto existingIt = _meshes.begin();
	for (const auto &entry: rawObjects) {
		const auto &mesh				  = entry.second;
		std::shared_ptr<GPUMesh> &gpuMesh = *existingIt;

		if (mesh.getVertices().size() != gpuMesh->getVertexCount()
			|| mesh.getIndices().size()
				!= static_cast<size_t>(gpuMesh->getIndexCount())) {
			this->getLogger().info()
				<< "Mesh topology changed. Rebuild required.";
			return false;
		}

		std::vector<GPUVertex> gpuVertices;
		gpuVertices.reserve(mesh.getVertices().size());
		for (const auto &vertex: mesh.getVertices()) {
			gpuVertices.push_back(GPUVertex::createFromVertex(vertex));
		}

		if (gpuMesh.use_count() > 1) {
			// Another object draws this geometry: detach instead of uploading
			// into the shared buffers. The shared mesh keeps its content, and
			// its cache entry stays valid for the object that still uses it.
			this->getLogger().info()
				<< "Mesh is shared. Detaching before the update.";
			const uint32_t materialID = gpuMesh->getMaterialID();
			gpuMesh = std::make_shared<GPUMesh>(_deviceContext,
												std::move(gpuVertices),
												mesh.getIndices(), materialID);
		} else {
			// The content changes in place, so the mesh no longer matches the
			// cache key it was stored under.
			_deviceContext->getGeometryCache().forget(*gpuMesh);
			gpuMesh->updateVertices(gpuVertices);
		}
		++existingIt;
	}

	return true;
}

/////////////
// Getters //
/////////////

const std::vector<std::shared_ptr<evan::GPUMesh>> &
	evan::RenderObject::getMeshes() const
{
	return _meshes;
}

const std::string &evan::RenderObject::getPipelineLayer() const
{
	return _pipelineLayer;
}

void evan::RenderObject::setOffscreenVisible(bool visible) noexcept
{
	_offscreenVisible = visible;
}

bool evan::RenderObject::isOffscreenVisible() const noexcept
{
	return _offscreenVisible;
}
