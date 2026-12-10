#pragma once

#include <functional>
#include <optional>

#include <QObject>
#include <QTimer>

#include "application/ports/HoldObserverPort.h"
#include "infrastructure/input/JoystickReader.h"
#include "infrastructure/input/KeyMapping.h"

namespace vc::infra {

/**
 * Watches a key or a game controller button while it is held, for the soft mute: the push-to-talk of an ATC network
 * client. It only reads the state of the key (GetAsyncKeyState) or of the button (WinMM): nothing is registered or
 * hooked, so the other application keeps receiving it. Polled every kPollMs on the thread of the QApplication.
 */
class WindowsHoldObserver final : public QObject, public app::HoldObserverPort {
    Q_OBJECT
public:
    static constexpr int kPollMs = 20;

    explicit WindowsHoldObserver(QObject* parent = nullptr);

    void bind(const app::ButtonBinding& binding) override;
    [[nodiscard]] bool held() const override { return held_; }
    void setHandler(std::function<void(bool held)> handler) override { handler_ = std::move(handler); }

    /** Whether a hotkey is down now: its key and its modifiers (a modifier-only hotkey, e.g. "Ctrl", is that key) */
    [[nodiscard]] static bool isDown(const Hotkey& hotkey);

private:
    void poll();
    void setHeld(bool held);

    QTimer timer_;
    std::function<void(bool)> handler_;
    std::optional<Hotkey> key_;
    std::optional<JoystickButtonRef> button_;
    JoystickReader joysticks_;
    bool held_ = false;
};

}  // namespace vc::infra
