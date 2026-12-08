/*
** ETIB PROJECT, 2026
** evan
** File description:
** MovementEvent
*/

#include "evan/MovementEvent.hpp"

evan::MovementEvent &evan::MovementEvent::setForward(float forward) noexcept
{
	_forward = forward;
	return *this;
}

evan::MovementEvent &evan::MovementEvent::setRight(float right) noexcept
{
	_right = right;
	return *this;
}

evan::MovementEvent &evan::MovementEvent::setUp(float up) noexcept
{
	_up = up;
	return *this;
}

float evan::MovementEvent::getForward(void) const noexcept
{
	return _forward;
}

float evan::MovementEvent::getRight(void) const noexcept
{
	return _right;
}

float evan::MovementEvent::getUp(void) const noexcept
{
	return _up;
}

bool evan::MovementEvent::isNeutral(void) const noexcept
{
	return _forward == 0.0f && _right == 0.0f && _up == 0.0f;
}
