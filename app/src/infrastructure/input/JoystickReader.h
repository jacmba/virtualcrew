#pragma once

#include <array>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace vc::infra {

/** A game controller seen by WinMM */
struct JoystickState {
    unsigned id = 0;
    /** Product name (szPname); often the generic "Microsoft PC-joystick driver" shared by every device */
    std::string name;
    /** Bit n-1 set: button n (1-based) pressed. WinMM only reports buttons 1..32 */
    unsigned long buttons = 0;
    /** Stable identity "VID_xxxx&PID_yyyy#n" (n: occurrence among the devices with the same VID/PID); empty if unknown */
    std::string key;
    /** Readable name (OEM name from the registry, else the product name) */
    std::string label;
};

/**
 * A binding value. Formats:
 *  - "VID_294B&PID_1900#0/12|Honeycomb Alpha Flight Controls" (current: device key, button 1-based, optional label)
 *  - "<product name>/<button>" and "<index>/<button>" (legacy)
 */
struct JoystickButtonRef {
    std::string device;
    unsigned button = 0;
    /** Readable name, informative only */
    std::string label;
};

/** Highest button WinMM (joyGetPosEx dwButtons) can report; capture and runtime both read through it */
constexpr unsigned kJoystickMaxButton = 32;

[[nodiscard]] std::optional<JoystickButtonRef> parseJoystickValue(const std::string& value);
[[nodiscard]] std::string joystickValue(const std::string& device, unsigned button, const std::string& label = {});
/** "VID_294B&PID_1900#0" (uppercase hex) */
[[nodiscard]] std::string joystickDeviceKey(unsigned vendorId, unsigned productId, unsigned occurrence);
/** Text to show for a binding value: the readable label (or the device name) and the button */
[[nodiscard]] std::string joystickDisplayText(const std::string& value);

/** Reads the game controllers with WinMM (joyGetPosEx), device ids 0..15 */
class JoystickReader {
public:
    static constexpr unsigned kMaxDevices = 16;
    /** Interval to look for devices connected after the start */
    static constexpr std::chrono::milliseconds kRescanInterval{2000};

    /** The connected controllers and their buttons. Re-enumerates the devices every kRescanInterval */
    [[nodiscard]] std::vector<JoystickState> read();
    /** Forces a full enumeration at the next read() */
    void rescan() { lastScan_.reset(); }

    /** The device a reference points to (key, then legacy name, then legacy index); null if not connected */
    [[nodiscard]] static const JoystickState* resolve(const JoystickButtonRef& ref,
                                                      const std::vector<JoystickState>& states);
    /** Whether the referenced button is pressed in these states; false if the device is not found */
    [[nodiscard]] static bool isPressed(const JoystickButtonRef& ref, const std::vector<JoystickState>& states);

private:
    struct Known {
        std::string name;
        std::string key;
        std::string label;
    };
    std::vector<JoystickState> scan();

    /** Identity cached by device id until the device is unplugged */
    std::array<std::optional<Known>, kMaxDevices> known_;
    std::optional<std::chrono::steady_clock::time_point> lastScan_;
};

}  // namespace vc::infra
