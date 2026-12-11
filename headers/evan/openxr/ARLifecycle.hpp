/*
** ETIB PROJECT, 2026
** evan
** File description:
** ARLifecycle
*/

#pragma once

namespace evan
{
	/**
	 * @brief The AR state the application asked for and the state it got.
	 *
	 * The class separates the preferred state (the last accepted
	 * setAREnabled() request, which survives a pause/resume) from the running
	 * state (what the passthrough subsystem actually does). nextStep() turns
	 * the pair plus the session state into the single action the backend must
	 * take, so applying the preference is idempotent.
	 */
	class ARLifecycle
	{
		public:
		/**
		 * @brief What the backend must do after a lifecycle event.
		 */
		enum class Step { None, Start, Stop };

		/**
		 * @brief Records the application intent (last setAREnabled request).
		 *
		 * @param enabled True when the application wants AR.
		 */
		void request(bool enabled);

		/**
		 * @brief The intent recorded by request().
		 *
		 * @return True when the application wants AR.
		 */
		[[nodiscard]] bool preferred() const;

		/**
		 * @brief Records the actual passthrough state after start()/stop().
		 *
		 * @param running True when passthrough is running.
		 */
		void setPassthroughRunning(bool running);

		/**
		 * @brief The actual passthrough state.
		 *
		 * @return True when passthrough is running.
		 */
		[[nodiscard]] bool passthroughRunning() const;

		/**
		 * @brief Action to take for the current pair of states.
		 *
		 * Returns Start when AR is wanted and the session is running without
		 * passthrough, and Stop when passthrough runs while AR is not wanted.
		 *
		 * @param sessionRunning True when xrBeginSession() has succeeded.
		 * @return The action the backend must apply.
		 */
		[[nodiscard]] Step nextStep(bool sessionRunning) const;

		private:
		bool _preferred			 = false;
		bool _passthroughRunning = false;
	};
}	 // namespace evan
