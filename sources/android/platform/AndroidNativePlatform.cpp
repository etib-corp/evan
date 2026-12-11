/*
** ETIB PROJECT, 2026
** evan
** File description:
** AndroidNativePlatform
*/

#include "evan/android/platform/AndroidNativePlatform.hpp"

#include <android_native_app_glue.h>

#include <stdexcept>

namespace
{
	/**
	 * @brief Reads the window of a glue application structure.
	 *
	 * Used to seed the base Android surface platform, which needs the window
	 * before the platform members are initialized.
	 *
	 * @param androidApp Pointer to an `android_app` (`void *`), possibly null.
	 * @return The window of the application, or nullptr.
	 */
	ANativeWindow *windowOf(void *androidApp)
	{
		auto *app = static_cast<struct android_app *>(androidApp);
		return app != nullptr ? app->window : nullptr;
	}
}	 // namespace

evan::AndroidNativePlatform::AndroidNativePlatform(
	const AndroidPlatformData &platformData)
	: AndroidSurfacePlatform(windowOf(platformData.androidApp))
	, _platformData(platformData)
{
	struct android_app *app = application();
	if (app == nullptr) {
		throw std::invalid_argument(
			"AndroidNativePlatform requires an android_app");
	}

	this->getLogger().info()
		<< "Initializing AndroidNativePlatform with application "
		<< static_cast<const void *>(app);

	app->userData = this;
	app->onAppCmd = &AndroidNativePlatform::onAppCommand;

	_appState.NativeWindow = app->window;
	_appState._inputQueue  = app->inputQueue;
	this->setNativeWindow(app->window);
}

evan::AndroidNativePlatform::~AndroidNativePlatform()
{
	struct android_app *app = application();
	if (app == nullptr || app->userData != this) {
		return;
	}

	this->getLogger().info()
		<< "Destroying AndroidNativePlatform and detaching from the "
		   "application";

	app->userData = nullptr;
	if (app->onAppCmd == &AndroidNativePlatform::onAppCommand) {
		app->onAppCmd = nullptr;
	}
}

////////////////////
// Public Methods //
////////////////////

bool evan::AndroidNativePlatform::shouldClose() const
{
	if (AndroidSurfacePlatform::shouldClose()) {
		return true;
	}

	const struct android_app *app = application();
	return app != nullptr && app->destroyRequested != 0;
}

std::vector<std::shared_ptr<utility::event::Event>>
	evan::AndroidNativePlatform::pollEvents(ADeviceBackend &deviceBackend)
{
	(void)deviceBackend;
	_lastError = Error::Ok;

	struct android_app *app = application();
	if (app == nullptr) {
		_lastError = Error::NotReady;
		return {};
	}

	for (;;) {
		// Blocking while the activity is not resumed, or has no window left to
		// present to, parks the engine loop instead of spinning on an empty
		// looper and keeps it from presenting to a destroyed surface. The
		// timeout is recomputed every round because processing a command
		// changes the state it depends on.
		const bool canRender =
			_appState._resumed && _appState.NativeWindow != nullptr;
		const int timeout = (!canRender && app->destroyRequested == 0) ? -1 : 0;

		int events					= 0;
		android_poll_source *source = nullptr;
		const int result = ALooper_pollOnce(timeout, nullptr, &events,
											reinterpret_cast<void **>(&source));

		if (result == ALOOPER_POLL_ERROR) {
			this->getLogger().error() << "Android looper polling failed";
			_lastError = Error::RuntimeError;
			break;
		}
		if (result < 0) {
			// Timeout, wake-up or callback without data: nothing left to do.
			break;
		}
		if (source != nullptr) {
			source->process(app, source);
		}
	}

	// The glue drains the input queue through the poll sources, but touch and
	// key events are not translated yet, so nothing is delivered to the
	// engine.
	return {};
}

///////////////////////
// Protected Methods //
///////////////////////

std::filesystem::path evan::AndroidNativePlatform::getDefaultCacheRoot() const
{
	const struct android_app *app = application();
	if (app == nullptr || app->activity == nullptr
		|| app->activity->internalDataPath == nullptr) {
		return {};
	}
	return std::filesystem::path(app->activity->internalDataPath);
}

void evan::AndroidNativePlatform::handleAppCommand(std::int32_t command)
{
	struct android_app *app = application();
	if (app == nullptr) {
		return;
	}

	switch (command) {
		case APP_CMD_INIT_WINDOW:
			if (app->window == nullptr) {
				this->getLogger().warning()
					<< "APP_CMD_INIT_WINDOW without a native window";
				break;
			}
			this->getLogger().info()
				<< "APP_CMD_INIT_WINDOW: adopting the native window";
			_appState.NativeWindow = app->window;
			this->setNativeWindow(app->window);
			break;
		case APP_CMD_TERM_WINDOW:
			this->getLogger().info()
				<< "APP_CMD_TERM_WINDOW: releasing the native window";
			_appState.NativeWindow = nullptr;
			this->setNativeWindow(nullptr);
			break;
		case APP_CMD_WINDOW_RESIZED:
		case APP_CMD_CONTENT_RECT_CHANGED: {
			// The extent is read from the window on demand, so the swapchain
			// notices the change on its own; the command is only traced.
			const VkExtent2D extent = this->getFramebufferExtent();
			this->getLogger().info()
				<< "Android window changed, framebuffer is now " << extent.width
				<< "x" << extent.height;
			break;
		}
		case APP_CMD_GAINED_FOCUS:
			_appState._focused = true;
			break;
		case APP_CMD_LOST_FOCUS:
			_appState._focused = false;
			break;
		case APP_CMD_RESUME:
			_appState._resumed = true;
			_appState._paused  = false;
			break;
		case APP_CMD_PAUSE:
			_appState._resumed = false;
			_appState._paused  = true;
			break;
		case APP_CMD_INPUT_CHANGED:
			_appState._inputQueue = app->inputQueue;
			break;
		case APP_CMD_DESTROY:
			this->getLogger().info() << "APP_CMD_DESTROY: application exiting";
			_appState._resumed = false;
			_appState._paused  = true;
			break;
		default:
			this->getLogger().debug()
				<< "Unhandled Android application command: " << command;
			break;
	}
}

/////////////////////
// Private Methods //
/////////////////////

void evan::AndroidNativePlatform::onAppCommand(struct android_app *app,
											   std::int32_t command)
{
	if (app == nullptr || app->userData == nullptr) {
		return;
	}

	static_cast<AndroidNativePlatform *>(app->userData)
		->handleAppCommand(command);
}

struct android_app *evan::AndroidNativePlatform::application() const
{
	return static_cast<struct android_app *>(_platformData.androidApp);
}
