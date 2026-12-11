/*
** ETIB PROJECT, 2026
** evan
** File description:
** AndroidNativePlatform
*/

#pragma once

#include "evan/android/AndroidSurfacePlatform.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

struct android_app;
struct AInputQueue;

namespace evan
{
	/**
	 * @brief Android windowed platform driven by `android_native_app_glue`.
	 *
	 * Presents through the `ANativeWindow` the glue delivers with
	 * `APP_CMD_INIT_WINDOW`, and turns the `android_app` lifecycle commands
	 * into state the engine can read. Compared to AndroidSurfacePlatform,
	 * which leaves the application looper to the host, this platform owns the
	 * glue callback: it installs `android_app::onAppCmd`, takes
	 * `android_app::userData` for itself and pumps the application looper from
	 * pollEvents().
	 *
	 * The platform references no OpenXR symbol, so a windowed Android build
	 * never pulls `libopenxr_loader.so` in.
	 *
	 * The application still provides `android_main()` and links
	 * `android_native_app_glue` itself, because it owns the entry point and
	 * the activity.
	 *
	 * The Vulkan surface is created from the current window when the engine is
	 * built, so build the engine only once `_appState.NativeWindow` is set, and
	 * stop presenting once it is cleared again. An application that needs to
	 * wait for the first window can pump the looper itself with
	 * `ALooper_pollOnce`; the commands still reach the platform, because it
	 * owns `android_app::onAppCmd`.
	 *
	 * @note Not thread-safe: `android_app` delivers its commands on the thread
	 * that runs `android_main()`, so pump the looper from that thread.
	 */
	class AndroidNativePlatform: public AndroidSurfacePlatform
	{
		public:
		/**
		 * @brief Android-specific data required to drive the application.
		 *
		 * Mirrors the data of the OpenXR Android platform, so an application
		 * can build either platform from the same values.
		 *
		 * @note This struct is only relevant for Android platforms and may be
		 * ignored or left empty on other platforms.
		 */
		struct AndroidPlatformData {
			/**
			 * @brief Pointer to the Android application VM (`JavaVM *`).
			 */
			void *applicationVM;

			/**
			 * @brief Pointer to the Android application activity (`jobject`).
			 */
			void *applicationActivity;

			/**
			 * @brief Pointer to the glue application structure
			 * (`struct android_app *`).
			 *
			 * This is the structure `android_main()` receives, and the only
			 * field this platform reads.
			 */
			void *androidApp;
		};

		/**
		 * @brief State of the Android activity, updated by the lifecycle
		 * commands.
		 *
		 * Mirrors the OpenXR Android application state, so hosts that follow
		 * one backend can follow the other.
		 */
		struct AndroidAppState {
#ifdef __ANDROID__
			/**
			 * @brief Native window currently attached to the activity.
			 *
			 * Null before `APP_CMD_INIT_WINDOW` and after
			 * `APP_CMD_TERM_WINDOW`.
			 */
			ANativeWindow *NativeWindow = nullptr;

			/**
			 * @brief Input queue currently attached to the activity.
			 *
			 * Null before `APP_CMD_INPUT_CHANGED` and after the queue is
			 * detached. No event is translated from it yet.
			 */
			AInputQueue *_inputQueue = nullptr;
#endif

			/**
			 * @brief True between `APP_CMD_RESUME` and `APP_CMD_PAUSE`.
			 *
			 * pollEvents() blocks while this is false, or while there is no
			 * window to present to, parking the engine loop in the background
			 * instead of spinning on an empty looper.
			 */
			bool _resumed = false;

			/**
			 * @brief True between `APP_CMD_PAUSE` and `APP_CMD_RESUME`.
			 */
			bool _paused = false;

			/**
			 * @brief True between `APP_CMD_GAINED_FOCUS` and
			 * `APP_CMD_LOST_FOCUS`.
			 */
			bool _focused = false;
		};

		/**
		 * @brief Constructs the platform around a glue application structure.
		 *
		 * Installs the platform as `android_app::onAppCmd` and
		 * `android_app::userData`, and adopts the window the activity already
		 * has (usually none before `APP_CMD_INIT_WINDOW`). Overwriting
		 * `userData` is what lets the glue hand the commands back to the
		 * platform, so the application must not use it for anything else.
		 *
		 * @param platformData The Android data of the running application.
		 *
		 * @throws std::invalid_argument When `androidApp` is null.
		 */
		explicit AndroidNativePlatform(const AndroidPlatformData &platformData);

		/**
		 * @brief Destructor for AndroidNativePlatform.
		 *
		 * Detaches the platform from the glue application structure so a
		 * destroyed platform is never called back. The native window is owned
		 * by the application and is not released.
		 */
		~AndroidNativePlatform() override;

		/**
		 * @brief The platform registers itself in the application it was built
		 * from, so it cannot be copied.
		 */
		AndroidNativePlatform(const AndroidNativePlatform &) = delete;

		/**
		 * @brief The platform registers itself in the application it was built
		 * from, so it cannot be assigned.
		 */
		AndroidNativePlatform &
			operator=(const AndroidNativePlatform &) = delete;

		/**
		 * @brief Check whether the activity asked the application to exit.
		 *
		 * @return True once `android_app::destroyRequested` is set, or after
		 * requestClose() was called.
		 */
		bool shouldClose() const override;

		/**
		 * @brief Pump the application looper and process its commands.
		 *
		 * Drives `android_native_app_glue`: lifecycle commands update
		 * `_appState` and the native window of the platform, and the glue
		 * drains the input queue. While the activity is not resumed, or has no
		 * window to present to, the call blocks until the next event, which
		 * keeps a backgrounded or window-less application from spinning or
		 * presenting to a destroyed surface; otherwise it returns immediately.
		 *
		 * @param deviceBackend Unused.
		 * @return An empty event list: touch and key translation is not part
		 * of this platform yet.
		 */
		std::vector<std::shared_ptr<utility::event::Event>>
			pollEvents(ADeviceBackend &deviceBackend) override;

		/**
		 * @brief State of the Android activity.
		 */
		AndroidAppState _appState = {};

		protected:
		/**
		 * @brief Get the directory the application may write user data to.
		 *
		 * The glue activity exposes its private files directory without JNI
		 * (`ANativeActivity::internalDataPath`), so it is used as the writable
		 * root of the pipeline cache. The files directory persists across
		 * launches, which the system cache directory does not guarantee.
		 *
		 * @return The application files directory, or an empty path when the
		 * activity does not provide one.
		 */
		[[nodiscard]] std::filesystem::path getCacheRoot() const override;

		/**
		 * @brief Apply one `APP_CMD_*` command to the platform state.
		 *
		 * @param command The command received from the glue.
		 */
		void handleAppCommand(std::int32_t command);

		private:
		/**
		 * @brief Glue callback installed as `android_app::onAppCmd`.
		 *
		 * @param app The glue application structure.
		 * @param command The command received from the glue.
		 */
		static void onAppCommand(struct android_app *app, std::int32_t command);

		/**
		 * @brief The glue application structure, if any.
		 *
		 * @return A pointer to the application, or nullptr.
		 */
		struct android_app *application() const;

		/**
		 * @brief Android data the platform was created from.
		 */
		AndroidPlatformData _platformData {};
	};
}	 // namespace evan
