#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace vc::infra {

/** A game controller seen by WinMM */
struct JoystickState {
    unsigned id = 0;
    /** Product name (szPname) */
    std::string name;
    /** Bit n-1 set: button n (1-based) pressed */
    unsigned long buttons = 0;
};

/** A binding value "<product name>/<button 1-based>" or "<index>/<button>" */
struct JoystickButtonRef {
    std::string device;
    unsigned button = 0;
};

[[nodiscard]] std::optional<JoystickButtonRef> parseJoystickValue(const std::string& value);
[[nodiscard]] std::string joystickValue(const std::string& device, unsigned button);

/** Reads the game controllers with WinMM (joyGetPosEx), device ids 0..15 */
class JoystickReader {
public:
    static constexpr unsigned kMaxDevices = 16;

    /** The connected controllers and their buttons */
    [[nodiscard]] std::vector<JoystickState> read();

    /** Whether the referenced button is pressed in these states; false if the device is not found */
    [[nodiscard]] static bool isPressed(const JoystickButtonRef& ref, const std::vector<JoystickState>& states);

private:
    /** Names cached by device id until the device is unplugged */
    std::array<std::optional<std::string>, kMaxDevices> names_;
};

}  // namespace vc::infra
