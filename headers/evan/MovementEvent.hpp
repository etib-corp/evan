/*
** ETIB PROJECT, 2026
** evan
** File description:
** MovementEvent
*/

#pragma once

#include <utility/event/event.hpp>

namespace evan
{
	/**
	 * @brief Continuous camera movement requested by held keys.
	 *
	 * The desktop platform polls the held movement keys once per frame and
	 * publishes the resulting axis as a MovementEvent instead of inventing
	 * KeyboardEvents. Keyboard events keep carrying the real key state and
	 * modifiers, so UI consumers such as text editors never see a synthetic
	 * key press without the modifiers that were held with it.
	 *
	 * Each component is the sum of the held keys in that direction: positive
	 * forward is the camera forward vector, positive right is the camera right
	 * vector and positive up is the camera up vector.
	 */
	class MovementEvent: public utility::event::Event
	{
		public:
		/**
		 * @brief Default constructor.
		 */
		explicit MovementEvent(void) = default;

		/**
		 * @brief Default destructor.
		 */
		~MovementEvent(void) override = default;

		/**
		 * @brief Set the forward movement amount.
		 * @param forward Forward axis, positive along the camera forward.
		 * @return Reference to this event for method chaining.
		 */
		MovementEvent &setForward(float forward) noexcept;

		/**
		 * @brief Set the right movement amount.
		 * @param right Right axis, positive along the camera right.
		 * @return Reference to this event for method chaining.
		 */
		MovementEvent &setRight(float right) noexcept;

		/**
		 * @brief Set the up movement amount.
		 * @param up Up axis, positive along the camera up.
		 * @return Reference to this event for method chaining.
		 */
		MovementEvent &setUp(float up) noexcept;

		/**
		 * @brief Get the forward movement amount.
		 * @return Forward axis, positive along the camera forward.
		 */
		float getForward(void) const noexcept;

		/**
		 * @brief Get the right movement amount.
		 * @return Right axis, positive along the camera right.
		 */
		float getRight(void) const noexcept;

		/**
		 * @brief Get the up movement amount.
		 * @return Up axis, positive along the camera up.
		 */
		float getUp(void) const noexcept;

		/**
		 * @brief Check whether the event requests no movement.
		 * @return True when all three axes are zero.
		 */
		bool isNeutral(void) const noexcept;

		private:
		float _forward { 0.0f }; /**< Camera-forward axis. */
		float _right { 0.0f };	 /**< Camera-right axis. */
		float _up { 0.0f };		 /**< Camera-up axis. */
	};
}	 // namespace evan
