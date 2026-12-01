#include "infrastructure/input/GlobalHotkeys.h"

#include <QCoreApplication>
#include <QDebug>
#include <algorithm>

#include "infrastructure/input/KeyMapping.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace vc::infra {

GlobalHotkeys::GlobalHotkeys() {
    if (auto* application = QCoreApplication::instance()) {
        application->installNativeEventFilter(this);
    }
}

GlobalHotkeys::~GlobalHotkeys() {
    for (const int id : std::vector<int>(registered_)) {
        unbind(id);
    }
    if (auto* application = QCoreApplication::instance()) {
        application->removeNativeEventFilter(this);
    }
}

void GlobalHotkeys::unbind(int id) {
    const auto it = std::find(registered_.begin(), registered_.end(), id);
    if (it != registered_.end()) {
        UnregisterHotKey(nullptr, id);
        registered_.erase(it);
    }
}

bool GlobalHotkeys::bind(int id, const std::string& keySequence) {
    unbind(id);
    if (keySequence.empty()) {
        return true;
    }
    const auto hotkey = parseHotkey(QString::fromStdString(keySequence));
    if (!hotkey) {
        qWarning().noquote() << "Keyboard shortcut not supported:" << QString::fromStdString(keySequence);
        return false;
    }
    if (!RegisterHotKey(nullptr, id, hotkey->modifiers, hotkey->virtualKey)) {
        qWarning().noquote() << "Keyboard shortcut" << QString::fromStdString(keySequence)
                             << "could not be registered (already used by another application?), error"
                             << GetLastError();
        return false;
    }
    registered_.push_back(id);
    return true;
}

std::vector<int> GlobalHotkeys::takePressed() {
    auto taken = std::move(pressed_);
    pressed_.clear();
    return taken;
}

bool GlobalHotkeys::nativeEventFilter(const QByteArray& eventType, void* message, qintptr*) {
    if (eventType != "windows_generic_MSG" && eventType != "windows_dispatcher_MSG") {
        return false;
    }
    const MSG* msg = static_cast<const MSG*>(message);
    if (msg->message != WM_HOTKEY) {
        return false;
    }
    const int id = static_cast<int>(msg->wParam);
    if (std::find(registered_.begin(), registered_.end(), id) == registered_.end()) {
        return false;
    }
    pressed_.push_back(id);
    return true;
}

}  // namespace vc::infra
