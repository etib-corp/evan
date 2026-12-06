/*
** ETIB PROJECT, 2026
** evan
** File description:
** IPlatform
*/

#include "evan/IPlatform.hpp"

#include "evan/PipelineCachePath.hpp"

std::filesystem::path evan::IPlatform::getPipelineCachePath() const
{
	return resolvePipelineCachePath(this->getCacheRoot());
}
