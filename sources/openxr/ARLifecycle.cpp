/*
** ETIB PROJECT, 2026
** evan
** File description:
** ARLifecycle
*/

#include "evan/openxr/ARLifecycle.hpp"

void evan::ARLifecycle::request(bool enabled)
{
	_preferred = enabled;
}

bool evan::ARLifecycle::preferred() const
{
	return _preferred;
}

void evan::ARLifecycle::setPassthroughRunning(bool running)
{
	_passthroughRunning = running;
}

bool evan::ARLifecycle::passthroughRunning() const
{
	return _passthroughRunning;
}

evan::ARLifecycle::Step evan::ARLifecycle::nextStep(bool sessionRunning) const
{
	const bool want = _preferred && sessionRunning;

	if (want && !_passthroughRunning) {
		return Step::Start;
	}
	if (!want && _passthroughRunning) {
		return Step::Stop;
	}
	return Step::None;
}
