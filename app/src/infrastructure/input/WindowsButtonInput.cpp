#include "infrastructure/input/WindowsButtonInput.h"

#include <QDebug>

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
    button.present = false;
}

bool WindowsButtonInput::update(JoystickButton& button, const std::vector<JoystickState>& states) {
    const auto* state = JoystickReader::resolve(*button.ref, states);
    if (state == nullptr) {
        button.present = false;
        button.wasPressed = false;
        return false;
    }
    const bool pressed = (state->buttons & (1ul << (button.ref->button - 1))) != 0;
    // Just appeared (or just bound) with the button held: not a press until released
    const bool edge = pressed && !button.wasPressed && button.present;
    button.present = true;
    button.wasPressed = pressed;
    return edge;
}

void WindowsButtonInput::logBinding(const char* name, const JoystickButton& button,
                                    const std::vector<JoystickState>& states, std::string_view note) {
    if (!button.ref) {
        return;
    }
    const QString origin = note.empty() ? QString() : " (" + QString::fromUtf8(note.data(), static_cast<qsizetype>(note.size())) + ")";
    const auto* state = JoystickReader::resolve(*button.ref, states);
    if (state == nullptr) {
        qWarning().noquote() << "Controller button" << name << "bound to" << QString::fromStdString(button.ref->device)
                             << "button" << button.ref->button << ": device not found (watching for it)" + origin;
        return;
    }
    qInfo().noquote() << "Controller button" << name << "bound to device" << QString::fromStdString(state->key)
                      << "'" + QString::fromStdString(state->label) + "' (id" << state->id << ") button"
                      << button.ref->button << origin;
}

void WindowsButtonInput::bind(const app::ButtonBinding& primary, const app::ButtonBinding& secondary,
                              std::string_view primaryNote, std::string_view secondaryNote) {
    hotkeys_.bind(kPrimaryHotkey, primary.kind == Kind::Keyboard ? primary.value : std::string{});
    hotkeys_.bind(kSecondaryHotkey, secondary.kind == Kind::Keyboard ? secondary.value : std::string{});

    bindJoystick(primary_, primary);
    bindJoystick(secondary_, secondary);
    if (primary_.ref || secondary_.ref) {
        // the buttons already held do not count as a press
        joysticks_.rescan();
        const auto states = joysticks_.read();
        for (auto* button : {&primary_, &secondary_}) {
            if (button->ref) {
                update(*button, states);
            }
        }
        logBinding("primary", primary_, states, primaryNote);
        logBinding("secondary", secondary_, states, secondaryNote);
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
        const bool wasPresent = button->present;
        if (update(*button, states)) {
            requests_.push_back(button->request);
        }
        if (wasPresent && !button->present) {
            qWarning() << "Controller bound to a button disconnected; watching for it";
        } else if (!wasPresent && button->present) {
            qInfo() << "Bound controller found:" << QString::fromStdString(button->ref->device);
        }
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
