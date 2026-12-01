#include "infrastructure/input/WindowsButtonInput.h"

namespace vc::infra {

using Kind = app::ButtonBinding::Kind;

WindowsButtonInput::WindowsButtonInput(QObject* parent) : QObject(parent) {
    primary_.request = app::SimulatorRequest::PrimaryButton;
    secondary_.request = app::SimulatorRequest::SecondaryButton;
    timer_.setInterval(kPollMs);
    connect(&timer_, &QTimer::timeout, this, &WindowsButtonInput::pollJoysticks);
}

void WindowsButtonInput::bindJoystick(JoystickButton& button, const app::ButtonBinding& binding) {
    button.ref = binding.kind == Kind::Joystick ? parseJoystickValue(binding.value) : std::nullopt;
    button.wasPressed = false;
}

void WindowsButtonInput::bind(const app::ButtonBinding& primary, const app::ButtonBinding& secondary) {
    hotkeys_.bind(kPrimaryHotkey, primary.kind == Kind::Keyboard ? primary.value : std::string{});
    hotkeys_.bind(kSecondaryHotkey, secondary.kind == Kind::Keyboard ? secondary.value : std::string{});

    bindJoystick(primary_, primary);
    bindJoystick(secondary_, secondary);
    if (primary_.ref || secondary_.ref) {
        // the buttons already held do not count as a press
        const auto states = joysticks_.read();
        for (auto* button : {&primary_, &secondary_}) {
            button->wasPressed = button->ref && JoystickReader::isPressed(*button->ref, states);
        }
        timer_.start();
    } else {
        timer_.stop();
    }
}

void WindowsButtonInput::pollJoysticks() {
    const auto states = joysticks_.read();
    for (auto* button : {&primary_, &secondary_}) {
        if (!button->ref) {
            continue;
        }
        const bool pressed = JoystickReader::isPressed(*button->ref, states);
        if (pressed && !button->wasPressed) {
            requests_.push_back(button->request);
        }
        button->wasPressed = pressed;
    }
}

std::vector<app::SimulatorRequest> WindowsButtonInput::takeRequests() {
    for (const int id : hotkeys_.takePressed()) {
        requests_.push_back(id == kPrimaryHotkey ? app::SimulatorRequest::PrimaryButton
                                                 : app::SimulatorRequest::SecondaryButton);
    }
    auto taken = std::move(requests_);
    requests_.clear();
    return taken;
}

}  // namespace vc::infra
