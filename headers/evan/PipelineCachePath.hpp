/*
** ETIB PROJECT, 2026
** evan
** File description:
** PipelineCachePath
*/

#pragma once

#include <filesystem>

namespace utility
{
	class RessourceProvider;
}	 // namespace utility

namespace evan
{
	class IPlatform;

	/**
	 * @brief Resolves the pipeline cache path from an explicit cache root.
	 *
	 * The environment variables still take precedence over @p cacheRoot:
	 * - `EVAN_PIPELINE_CACHE_DISABLE`, set to a non-empty value other than
	 *   `0`, disables persistence entirely.
	 * - `EVAN_PIPELINE_CACHE_DIR` overrides the cache root directory, which
	 *   lets an application keep the blob next to its own build output.
	 *
	 * @param cacheRoot Directory the blob is stored under when no override is
	 * set, for example the platform cache root. An empty root keeps the cache
	 * in memory only.
	 * @return `<cacheRoot>/evan/pipeline.bin`, or an empty path to disable
	 * persistence.
	 */
	std::filesystem::path
		resolvePipelineCachePath(const std::filesystem::path &cacheRoot);

	/**
	 * @brief Resolves the path where the Vulkan pipeline cache is persisted.
	 *
	 * The returned path is where the cache blob written by
	 * `PipelineCache::persist()` is stored, and where the next run looks for
	 * a blob to reuse, so pipelines are not recompiled from scratch on every
	 * launch.
	 *
	 * Precedence:
	 * 1. `EVAN_PIPELINE_CACHE_DISABLE` (non-empty, not `0`) -> empty path.
	 * 2. `EVAN_PIPELINE_CACHE_DIR` (non-empty) -> `<dir>/evan/pipeline.bin`.
	 * 3. Provider writable root -> `<root>/evan/pipeline.bin`.
	 * 4. Platform cache root -> `<root>/evan/pipeline.bin`.
	 * 5. Otherwise an empty path, in which case the pipeline cache is kept in
	 * memory only.
	 *
	 * @param provider Resource provider owning the SystemIO whose writable
	 * root may hold machine-owned files.
	 * @param platform Platform providing the OS cache root fallback.
	 * @return The path of the pipeline cache blob, or an empty path to disable
	 * persistence.
	 */
	std::filesystem::path
		resolvePipelineCachePath(const utility::RessourceProvider &provider,
								 const IPlatform &platform);
}	 // namespace evan
