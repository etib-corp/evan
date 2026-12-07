/*
** ETIB PROJECT, 2026
** evan
** File description:
** PipelineCachePath
*/

#include "evan/PipelineCachePath.hpp"

#include "evan/IPlatform.hpp"

#include <utility/logging/default_logger.hpp>
#include <utility/ressource_provider.hpp>
#include <utility/system_io/system_io.hpp>

#include <cstdlib>
#include <string>

namespace
{
	/**
	 * @brief Name given to the logger of the resolver.
	 */
	constexpr const char *kLoggerName = "evan::resolvePipelineCachePath";

	/**
	 * @brief Environment variable overriding the pipeline cache directory.
	 */
	constexpr const char *kCacheDirVariable = "EVAN_PIPELINE_CACHE_DIR";

	/**
	 * @brief Environment variable disabling pipeline cache persistence.
	 */
	constexpr const char *kDisableVariable = "EVAN_PIPELINE_CACHE_DISABLE";

	/**
	 * @brief Directory, inside the cache root, holding Evan blobs.
	 */
	constexpr const char *kCacheSubDirectory = "evan";

	/**
	 * @brief Name of the persisted pipeline cache blob.
	 */
	constexpr const char *kCacheFileName = "pipeline.bin";

	/**
	 * @brief Environment overrides applied before any cache root is used.
	 */
	struct EnvironmentOverrides {
		bool disabled = false;

		/**
		 * @brief Directory given to `EVAN_PIPELINE_CACHE_DIR`, empty when
		 * unset.
		 */
		std::filesystem::path cacheRoot;
	};

	/**
	 * @brief Reads an environment variable.
	 *
	 * @param name Name of the variable to read.
	 * @return The value of the variable, or an empty string when it is not
	 * set.
	 */
	std::string getEnvironment(const char *name)
	{
		const char *value = std::getenv(name);
		return value != nullptr ? std::string(value) : std::string();
	}

	/**
	 * @brief Decodes the environment variable overrides.
	 *
	 * This is the only place where the pipeline cache environment variables
	 * are parsed, so both resolver overloads share the same policy.
	 *
	 * @return The overrides to apply, or none when the variables are unset.
	 */
	EnvironmentOverrides readEnvironmentOverrides()
	{
		EnvironmentOverrides overrides;
		const char *disabled = std::getenv(kDisableVariable);

		overrides.disabled =
			disabled != nullptr && disabled[0] != '\0' && disabled[0] != '0';

		const std::string overridden = getEnvironment(kCacheDirVariable);
		if (!overridden.empty()) {
			overrides.cacheRoot = overridden;
		}
		return overrides;
	}

	/**
	 * @brief Builds the blob path below a cache root.
	 *
	 * @param cacheRoot Directory holding the `evan` sub-directory.
	 * @return `<cacheRoot>/evan/pipeline.bin`.
	 */
	std::filesystem::path cacheFilePath(const std::filesystem::path &cacheRoot)
	{
		return cacheRoot / kCacheSubDirectory / kCacheFileName;
	}
}	 // namespace

std::filesystem::path
	evan::resolvePipelineCachePath(const std::filesystem::path &cacheRoot)
{
	utility::logging::DefaultLogger logger(kLoggerName);
	const EnvironmentOverrides overrides = readEnvironmentOverrides();

	if (overrides.disabled) {
		logger.info() << "Pipeline cache persistence disabled through "
					  << kDisableVariable << ".";
		return {};
	}

	if (!overrides.cacheRoot.empty()) {
		return cacheFilePath(overrides.cacheRoot);
	}

	if (cacheRoot.empty()) {
		logger.info() << "No writable cache directory found; pipeline cache "
						 "persistence disabled.";
		return {};
	}

	return cacheFilePath(cacheRoot);
}

std::filesystem::path
	evan::resolvePipelineCachePath(const utility::RessourceProvider &provider,
								   const IPlatform &platform)
{
	utility::logging::DefaultLogger logger(kLoggerName);
	const EnvironmentOverrides overrides = readEnvironmentOverrides();

	if (overrides.disabled) {
		logger.info() << "Pipeline cache persistence disabled through "
					  << kDisableVariable << ".";
		return {};
	}

	if (!overrides.cacheRoot.empty()) {
		const std::filesystem::path path = cacheFilePath(overrides.cacheRoot);
		logger.info() << "Pipeline cache directory overridden through "
					  << kCacheDirVariable << ": " << path.string();
		return path;
	}

	const std::filesystem::path &providerRoot =
		provider.getSystemInterface().getWritableRoot();
	if (!providerRoot.empty()) {
		const std::filesystem::path path = cacheFilePath(providerRoot);
		logger.info()
			<< "Pipeline cache stored under the resource provider writable "
			   "root: "
			<< path.string();
		return path;
	}

	const std::filesystem::path platformRoot = platform.getCacheRoot();
	if (!platformRoot.empty()) {
		const std::filesystem::path path = cacheFilePath(platformRoot);
		logger.info() << "Pipeline cache stored under the platform cache root: "
					  << path.string();
		return path;
	}

	logger.info() << "No writable cache directory found; pipeline cache "
					 "persistence disabled.";
	return {};
}
