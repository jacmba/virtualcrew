#pragma once

#include <QObject>
#include <QTimer>

#include "application/ports/ButtonInputPort.h"
#include "infrastructure/input/GlobalHotkeys.h"
#include "infrastructure/input/JoystickReader.h"

namespace vc::infra {

/**
 * Buttons of the crew on the keyboard (global hotkeys) and on game controllers (polled with WinMM). Needs a running
 * QApplication and lives in its thread.
 */
class WindowsButtonInput final : public QObject, public app::ButtonInputPort {
    Q_OBJECT
public:
    static constexpr int kPollMs = 30;

    explicit WindowsButtonInput(QObject* parent = nullptr);

    void bind(const app::ButtonBinding& primary, const app::ButtonBinding& secondary, std::string_view primaryNote = {},
              std::string_view secondaryNote = {}) override;
    [[nodiscard]] std::vector<app::SimulatorRequest> takeRequests() override;

private:
    struct JoystickButton {
        std::optional<JoystickButtonRef> ref;
        app::SimulatorRequest request = app::SimulatorRequest::PrimaryButton;
        bool wasPressed = false;
        /** The device was found at the last poll (a held button on a device that just appeared is not a press) */
        bool present = false;
    };

    void pollJoysticks();
    static void bindJoystick(JoystickButton& button, const app::ButtonBinding& binding);
    /** Updates present/wasPressed from the states; returns true on a rising edge of a present device */
    static bool update(JoystickButton& button, const std::vector<JoystickState>& states);
    static void logBinding(const char* name, const JoystickButton& button, const std::vector<JoystickState>& states,
                           std::string_view note);

    static constexpr int kPrimaryHotkey = 1;
    static constexpr int kSecondaryHotkey = 2;

    GlobalHotkeys hotkeys_;
    JoystickReader joysticks_;
    QTimer timer_;
    JoystickButton primary_;
    JoystickButton secondary_;
    std::vector<app::SimulatorRequest> requests_;
};

}  // namespace vc::infra
