#include "infrastructure/input/WindowsHoldObserver.h"

#include <QDebug>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace vc::infra {

namespace {

bool keyDown(int virtualKey) {
    return (GetAsyncKeyState(virtualKey) & 0x8000) != 0;
}

}  // namespace

WindowsHoldObserver::WindowsHoldObserver(QObject* parent) : QObject(parent) {
    timer_.setInterval(kPollMs);
    connect(&timer_, &QTimer::timeout, this, &WindowsHoldObserver::poll);
}

bool WindowsHoldObserver::isDown(const Hotkey& hotkey) {
    if (!keyDown(static_cast<int>(hotkey.virtualKey))) {
        return false;
    }
    // the modifiers of the hotkey must be down too (extra ones held are tolerated: the user holds them for his own use)
    return (!(hotkey.modifiers & MOD_CONTROL) || keyDown(VK_CONTROL)) && (!(hotkey.modifiers & MOD_SHIFT) || keyDown(VK_SHIFT)) &&
           (!(hotkey.modifiers & MOD_ALT) || keyDown(VK_MENU)) &&
           (!(hotkey.modifiers & MOD_WIN) || keyDown(VK_LWIN) || keyDown(VK_RWIN));
}

void WindowsHoldObserver::bind(const app::ButtonBinding& binding) {
    key_.reset();
    button_.reset();
    if (binding.kind == app::ButtonBinding::Kind::Keyboard) {
        key_ = parseHotkey(QString::fromStdString(binding.value));
        if (!key_ && !binding.value.empty()) {
            qWarning().noquote() << "Soft mute key not supported:" << QString::fromStdString(binding.value);
        }
    } else if (binding.kind == app::ButtonBinding::Kind::Joystick) {
        button_ = parseJoystickValue(binding.value);
        joysticks_.rescan();
    }
    if (key_ || button_) {
        timer_.start();
        qInfo().noquote() << "Soft mute observes" << QString::fromStdString(binding.value) << "(passive, never taken from other applications)";
    } else {
        timer_.stop();
    }
    poll();  // a released or removed binding reports "not held" at once
}

void WindowsHoldObserver::setHeld(bool held) {
    if (held == held_) {
        return;
    }
    held_ = held;
    if (handler_) {
        handler_(held);
    }
}

void WindowsHoldObserver::poll() {
    bool down = false;
    if (key_) {
        down = isDown(*key_);
    } else if (button_) {
        down = JoystickReader::isPressed(*button_, joysticks_.read());
    }
    setHeld(down);
}

}  // namespace vc::infra
