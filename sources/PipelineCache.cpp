j/*
** ETIB PROJECT, 2026
** evan
** File description:
** PipelineCache
*/

#include "evan/PipelineCache.hpp"

#include <utility/system_io/system_io.hpp>

#include <cstring>
#include <memory>

namespace
{
	/**
	 * @brief Size of the header carried by every pipeline cache blob.
	 */
	constexpr std::size_t kHeaderSize = sizeof(VkPipelineCacheHeaderVersionOne);
}	 // namespace

VkPipelineCacheHeaderVersionOne evan::PipelineCache::buildHeader(
	const VkPhysicalDeviceProperties &properties)
{
	VkPipelineCacheHeaderVersionOne header {};

	header.headerSize	 = static_cast<uint32_t>(kHeaderSize);
	header.headerVersion = VK_PIPELINE_CACHE_HEADER_VERSION_ONE;
	header.vendorID		 = properties.vendorID;
	header.deviceID		 = properties.deviceID;
	std::memcpy(header.pipelineCacheUUID, properties.pipelineCacheUUID,
				VK_UUID_SIZE);

	return header;
}

bool evan::PipelineCache::isBlobCompatible(
	const std::vector<std::byte> &blob,
	const VkPipelineCacheHeaderVersionOne &expected)
{
	if (blob.size() < kHeaderSize) {
		return false;
	}

	VkPipelineCacheHeaderVersionOne header {};
	std::memcpy(&header, blob.data(), kHeaderSize);

	return header.headerSize >= static_cast<uint32_t>(kHeaderSize)
		&& header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE
		&& header.vendorID == expected.vendorID
		&& header.deviceID == expected.deviceID
		&& std::memcmp(header.pipelineCacheUUID, expected.pipelineCacheUUID,
					   VK_UUID_SIZE)
		== 0;
}

bool evan::PipelineCache::readBlob(utility::SystemIO &io,
								   const std::filesystem::path &path,
								   std::vector<std::byte> &blob)
{
	blob.clear();
	if (path.empty()) {
		return false;
	}

	const std::shared_ptr<utility::File> file = io.add(path);
	if (file == nullptr) {
		return false;
	}
	blob = file->data();
	// The blob can be tens of megabytes; drop it from the asset map so it is
	// not retained for the whole process lifetime.
	io.remove(path, false);

	if (blob.empty()) {
		return false;
	}
	return true;
}

bool evan::PipelineCache::writeBlob(utility::SystemIO &io,
									const std::filesystem::path &path,
									const std::vector<std::byte> &blob)
{
	if (path.empty() || blob.empty()) {
		return false;
	}

	return io.create(path, blob) != nullptr;
}

void evan::PipelineCache::init(VkDevice device, VkPhysicalDevice physicalDevice,
							   utility::SystemIO &io,
							   const std::filesystem::path &path)
{
	_device = device;
	_io		= &io;
	_path	= path;

	if (_device == VK_NULL_HANDLE) {
		this->getLogger().warning()
			<< "No logical device given to the pipeline cache; pipelines "
			   "will be compiled uncached.";
		return;
	}

	VkPhysicalDeviceProperties properties {};
	vkGetPhysicalDeviceProperties(physicalDevice, &properties);
	_expectedHeader = buildHeader(properties);

	VkPipelineCacheCreateInfo createInfo {};
	createInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;

	std::vector<std::byte> blob;
	const bool reusable = this->isPersistent() && readBlob(*_io, _path, blob)
		&& isBlobCompatible(blob, _expectedHeader);

	if (reusable) {
		this->getLogger().info()
			<< "Reusing persisted pipeline cache: " << _path.string() << " ("
			<< blob.size() << " bytes).";
		createInfo.initialDataSize = blob.size();
		createInfo.pInitialData	   = blob.data();
	} else if (!this->isPersistent()) {
		this->getLogger().info()
			<< "Starting with an empty pipeline cache. Persistence is "
			   "disabled.";
	} else {
		this->getLogger().info()
			<< "Starting with an empty pipeline cache. No reusable blob at: "
			<< _path.string();
	}

	if (vkCreatePipelineCache(_device, &createInfo, nullptr, &_handle)
		== VK_SUCCESS) {
		return;
	}

	if (!reusable) {
		this->getLogger().error()
			<< "Failed to create the pipeline cache; pipelines will be "
			   "compiled uncached.";
		_handle = VK_NULL_HANDLE;
		return;
	}

	// A blob that passed our own validation can still be rejected by the
	// driver. Retry without it so pipeline creation stays possible.
	createInfo.initialDataSize = 0;
	createInfo.pInitialData	   = nullptr;
	if (vkCreatePipelineCache(_device, &createInfo, nullptr, &_handle)
		!= VK_SUCCESS) {
		this->getLogger().error()
			<< "Failed to create the pipeline cache; pipelines will be "
			   "compiled uncached.";
		_handle = VK_NULL_HANDLE;
		return;
	}
	this->getLogger().warning()
		<< "The driver rejected the persisted pipeline cache. It was "
		   "discarded and an empty cache was created instead.";
}

void evan::PipelineCache::persist()
{
	if (_handle == VK_NULL_HANDLE || !this->isPersistent()) {
		return;
	}

	std::size_t size = 0;
	if (vkGetPipelineCacheData(_device, _handle, &size, nullptr) != VK_SUCCESS
		|| size == 0) {
		this->getLogger().info()
			<< "Pipeline cache is empty; nothing to persist.";
		return;
	}

	std::vector<std::byte> blob(size);
	if (vkGetPipelineCacheData(_device, _handle, &size, blob.data())
		!= VK_SUCCESS) {
		this->getLogger().warning()
			<< "Failed to read the pipeline cache data.";
		return;
	}
	blob.resize(size);

	if (writeBlob(*_io, _path, blob)) {
		this->getLogger().info()
			<< "Persisted pipeline cache: " << _path.string() << " ("
			<< blob.size() << " bytes).";
		return;
	}
	this->getLogger().warning()
		<< "Failed to persist the pipeline cache to: " << _path.string();
}

void evan::PipelineCache::destroy(VkDevice device)
{
	if (_handle == VK_NULL_HANDLE) {
		return;
	}

	vkDestroyPipelineCache(device, _handle, nullptr);
	_handle = VK_NULL_HANDLE;
	_device = VK_NULL_HANDLE;
}
