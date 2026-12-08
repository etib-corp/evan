/*
** ETIB PROJECT, 2026
** evan
** File description:
** IDesktopPlatform
*/

#include <cmath>
#include <math.h>

#include "evan/glfw/IDesktopPlatform.hpp"

evan::IDesktopPlatform::~IDesktopPlatform()
{
	this->getLogger().info()
		<< "Destroying IDesktopPlatform and releasing associated resources...";

	if (_window != nullptr) {
		glfwDestroyWindow(_window);
		_window = nullptr;
	}
	// _glfwContext releases here; the last instance calls glfwTerminate().
}

////////////////////
// Public Methods //
////////////////////

std::shared_ptr<evan::ADeviceBackend>
	evan::IDesktopPlatform::createDeviceBackend() const
{
	this->getLogger().info()
		<< "Creating device backend for Desktop platform...";
	return std::make_shared<DesktopBackend>(*this);
}

std::shared_ptr<evan::ASwapchainContext>
	evan::IDesktopPlatform::createSwapchainContext(
		const DeviceContext &deviceContext) const
{
	this->getLogger().info()
		<< "Creating swapchain context for Desktop platform...";
	auto swapchainContext =
		std::make_shared<WindowSwapchainContext>(deviceContext, *this);

	auto viewportSize = swapchainContext->getViewportSize();
	VkExtent2D extent { static_cast<uint32_t>(viewportSize.x),
						static_cast<uint32_t>(viewportSize.y) };

	utility::graphic::ViewF view;
	ASwapchainContext::updateViewForExtent(view, extent);
	view.setClippingPlanes(1.0f, 4000.0f);

	this->getLogger().info()
		<< "Setting up view for Desktop platform with viewport size: "
		<< viewportSize;

	this->getLogger().info() << "Created view for Desktop platform: " << view;

	swapchainContext->setView(0, view);
	return swapchainContext;
}

std::vector<std::shared_ptr<utility::event::Event>>
	evan::IDesktopPlatform::pollEvents(ADeviceBackend &deviceBackend)
{
	this->getLogger().info() << "Polling events for Desktop platform...";
	_lastError = Error::Ok;
	glfwPollEvents();

	// Surface GLFW errors into the normalized taxonomy.
	const char *glfwErrorDescription = nullptr;
	if (glfwGetError(&glfwErrorDescription) != GLFW_NO_ERROR) {
		this->getLogger().error()
			<< "GLFW error: "
			<< (glfwErrorDescription ? glfwErrorDescription : "unknown");
		_lastError = Error::RuntimeError;
	}

	std::vector<std::shared_ptr<utility::event::Event>> events;

	// Held movement keys become a continuous movement event, not synthetic
	// KeyboardEvents: a fake key press without the real modifiers would
	// collapse a Shift+arrow text selection in UI consumers.
	this->getLogger().info()
		<< "Polling keyboard state for continuous movement...";
	if (auto movementEvent = getMovementEvent()) {
		events.push_back(std::move(movementEvent));
	}

	this->getLogger().info()
		<< "Processing keyboard events for Desktop platform...";
	events.insert(events.end(),
				  std::make_move_iterator(_keyboardEvents.begin()),
				  std::make_move_iterator(_keyboardEvents.end()));
	// Clear keyboard events after processing them
	_keyboardEvents.clear();

	this->getLogger().info()
		<< "Processing mouse button events for Desktop platform...";
	events.insert(events.end(),
				  std::make_move_iterator(_mouseButtonEvents.begin()),
				  std::make_move_iterator(_mouseButtonEvents.end()));

	// Clear mouse button events after processing them
	_mouseButtonEvents.clear();

	this->getLogger().info()
		<< "Processing mouse motion events for Desktop platform...";
	events.insert(events.end(),
				  std::make_move_iterator(_mouseMotionEvents.begin()),
				  std::make_move_iterator(_mouseMotionEvents.end()));

	// Clear mouse motion events after processing them
	_mouseMotionEvents.clear();

	this->getLogger().info()
		<< "Processing mouse wheel events for Desktop platform...";
	events.insert(events.end(),
				  std::make_move_iterator(_mouseWheelEvents.begin()),
				  std::make_move_iterator(_mouseWheelEvents.end()));

	// Clear mouse wheel events after processing them
	_mouseWheelEvents.clear();

	this->getLogger().info()
		<< "Processing cursor enter/leave events for Desktop platform...";
	events.insert(events.end(),
				  std::make_move_iterator(_cursorEnterEvents.begin()),
				  std::make_move_iterator(_cursorEnterEvents.end()));

	// Clear cursor enter/leave events after processing them
	_cursorEnterEvents.clear();

	this->getLogger().info()
		<< "Processing file drop events for Desktop platform...";
	events.insert(events.end(),
				  std::make_move_iterator(_fileDropEvents.begin()),
				  std::make_move_iterator(_fileDropEvents.end()));

	// Clear file drop events after processing them
	_fileDropEvents.clear();

	this->getLogger().info()
		<< "Processing text input events for Desktop platform...";
	events.insert(events.end(),
				  std::make_move_iterator(_textInputEvents.begin()),
				  std::make_move_iterator(_textInputEvents.end()));

	// Clear text input events after processing them
	_textInputEvents.clear();

	return events;
}

VkExtent2D evan::IDesktopPlatform::getFramebufferExtent() const
{
	int width  = 0;
	int height = 0;

	if (_window != nullptr) {
		glfwGetFramebufferSize(_window, &width, &height);
	}

	return { static_cast<uint32_t>(width > 0 ? width : 0),
			 static_cast<uint32_t>(height > 0 ? height : 0) };
}

std::vector<std::string>
	evan::IDesktopPlatform::getRequiredInstanceExtensions() const
{
	this->getLogger().info()
		<< "Getting required instance extensions for Desktop platform...";

	uint32_t glfwExtensionCount = 0;
	const char **glfwExtensions =
		glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
	std::vector<const char *> extensions(glfwExtensions,
										 glfwExtensions + glfwExtensionCount);

	extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
	if (enableValidationLayers == true) {
		this->getLogger().info() << "Validation layers are enabled. Adding "
									"VK_EXT_DEBUG_UTILS_EXTENSION_NAME to "
									"required instance extensions.";
		extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
	}
	return std::vector<std::string>(extensions.begin(), extensions.end());
}

bool evan::IDesktopPlatform::shouldClose() const
{
	this->getLogger().info() << "Checking if Desktop window should close...";
	return glfwWindowShouldClose(_window);
}

utility::event::KeyboardEvent::KeyCode
	evan::IDesktopPlatform::convertGlfwKeyToKeyCode(int glfwKey) const
{
	return static_cast<utility::event::KeyboardEvent::KeyCode>(glfwKey);
}

utility::event::MouseButtonEvent::Button
	evan::IDesktopPlatform::convertGlfwMouseButtonToButton(int glfwButton) const
{
	this->getLogger().info()
		<< "Converting GLFW mouse button to event button...";
	switch (glfwButton) {
		case GLFW_MOUSE_BUTTON_LEFT:
			return utility::event::MouseButtonEvent::Button::Left;
		case GLFW_MOUSE_BUTTON_RIGHT:
			return utility::event::MouseButtonEvent::Button::Right;
		case GLFW_MOUSE_BUTTON_MIDDLE:
			return utility::event::MouseButtonEvent::Button::Middle;
		case GLFW_MOUSE_BUTTON_4:
			return utility::event::MouseButtonEvent::Button::X1;
		case GLFW_MOUSE_BUTTON_5:
			return utility::event::MouseButtonEvent::Button::X2;
		default:
			return utility::event::MouseButtonEvent::Button::Unknown;
	}
}

utility::event::KeyboardEvent::KeyModifiers
	evan::IDesktopPlatform::convertGlfwModsToKeyModifiers(int glfwMods) const
{
	std::uint16_t result = 0;

	if (glfwMods & GLFW_MOD_SHIFT) {
		result |= static_cast<std::uint16_t>(
			utility::event::KeyboardEvent::KeyModifiers::Shift);
	}
	if (glfwMods & GLFW_MOD_CONTROL) {
		result |= static_cast<std::uint16_t>(
			utility::event::KeyboardEvent::KeyModifiers::Ctrl);
	}
	if (glfwMods & GLFW_MOD_ALT) {
		result |= static_cast<std::uint16_t>(
			utility::event::KeyboardEvent::KeyModifiers::Alt);
	}
	if (glfwMods & GLFW_MOD_SUPER) {
		result |= static_cast<std::uint16_t>(
			utility::event::KeyboardEvent::KeyModifiers::Gui);
	}

	return static_cast<utility::event::KeyboardEvent::KeyModifiers>(result);
}

utility::event::MouseMotionEvent::MousePosition
	evan::IDesktopPlatform::getMousePosition() const
{
	double xPos = 0.0;
	double yPos = 0.0;

	glfwGetCursorPos(_window, &xPos, &yPos);
	return convertCursorPosition(xPos, yPos);
}

utility::event::MouseMotionEvent::MousePosition
	evan::IDesktopPlatform::convertCursorPosition(double xPos,
												  double yPos) const
{
	int windowWidth		  = 0;
	int windowHeight	  = 0;
	int framebufferWidth  = 0;
	int framebufferHeight = 0;

	glfwGetWindowSize(_window, &windowWidth, &windowHeight);
	glfwGetFramebufferSize(_window, &framebufferWidth, &framebufferHeight);

	const float scaleX = windowWidth > 0
		? static_cast<float>(framebufferWidth) / static_cast<float>(windowWidth)
		: 1.0f;
	const float scaleY = windowHeight > 0
		? static_cast<float>(framebufferHeight)
			/ static_cast<float>(windowHeight)
		: 1.0f;

	return utility::event::MouseMotionEvent::MousePosition {
		static_cast<float>(xPos * scaleX), static_cast<float>(yPos * scaleY)
	};
}

std::shared_ptr<evan::MovementEvent>
	evan::IDesktopPlatform::getMovementEvent() const
{
	const auto isPressed = [this](int key) {
		return glfwGetKey(_window, key) == GLFW_PRESS;
	};

	float forward = 0.0f;
	float right	  = 0.0f;
	float up	  = 0.0f;

	if (isPressed(GLFW_KEY_W) || isPressed(GLFW_KEY_UP))
		forward += 1.0f;
	if (isPressed(GLFW_KEY_S) || isPressed(GLFW_KEY_DOWN))
		forward -= 1.0f;
	if (isPressed(GLFW_KEY_D) || isPressed(GLFW_KEY_RIGHT))
		right += 1.0f;
	if (isPressed(GLFW_KEY_A) || isPressed(GLFW_KEY_LEFT))
		right -= 1.0f;
	if (isPressed(GLFW_KEY_E))
		up += 1.0f;
	if (isPressed(GLFW_KEY_Q))
		up -= 1.0f;

	auto event = std::make_shared<evan::MovementEvent>();
	event->setForward(forward).setRight(right).setUp(up);
	if (event->isNeutral())
		return nullptr;
	return event;
}
