#pragma once

#include <string>
#include <string_view>

#include "CockpitAction.h"

namespace vc::domain {

/** What the pilot flying asks the pilot monitoring to set on the FCU (Airbus) or the MCP (Boeing) */
enum class AutoflightKind {
    /** The altitude window, in feet (a flight level is the same order, said differently) */
    Altitude,
    /** The heading window, in degrees (0..360, 360 is north as well) */
    Heading,
    /** The speed window in knots (IAS) */
    Speed,
    /** The speed window as a Mach number, in hundredths: 78 is .78 */
    Mach,
    /** Vertical speed in feet per minute, a multiple of 100, and the V/S mode */
    VerticalSpeed,
    /** A mode or a button of the panel, see AutoflightMode */
    Mode,
};

/**
 * The modes and buttons that can be ordered. The union of the 737 MCP and the Airbus FCU: an aircraft module rejects the
 * ones its panel does not have.
 */
enum class AutoflightMode {
    // both
    Approach,
    /** LOC (Airbus) or VOR/LOC (Boeing) */
    Localizer,
    /** The autopilot engaged (737: CMD A; Airbus: AP1, or the first one that is not engaged) */
    AutopilotOn,
    /** The autopilot disengaged */
    AutopilotOff,
    /** Autothrottle armed (737) / autothrust on (Airbus) */
    AutothrottleOn,
    AutothrottleOff,
    // Boeing MCP
    Lnav,
    Vnav,
    LevelChange,
    HeadingSelect,
    /** The V/S mode, at the vertical speed shown */
    VerticalSpeedMode,
    // Airbus FCU
    Autopilot1On,
    Autopilot1Off,
    Autopilot2On,
    Autopilot2Off,
    ManagedSpeed,
    SelectedSpeed,
    ManagedHeading,
    SelectedHeading,
    /** Push of the ALT knob: managed climb or descent */
    ManagedAltitude,
    /** Pull of the ALT knob towards a higher selected altitude */
    OpenClimb,
    /** Pull of the ALT knob towards a lower selected altitude */
    OpenDescent,
    Expedite,
};

/** One order of the pilot flying */
struct AutoflightOrder {
    AutoflightKind kind = AutoflightKind::Mode;
    /** Feet, degrees, knots, hundredths of Mach or feet per minute (negative: descent) */
    int value = 0;
    /** Altitude: said as a flight level ("flight level one two zero"), the readback says it the same way */
    bool flightLevel = false;
    AutoflightMode mode = AutoflightMode::Approach;

    bool operator==(const AutoflightOrder&) const = default;

    static AutoflightOrder altitude(int feet, bool flightLevel = false) {
        return {AutoflightKind::Altitude, feet, flightLevel, AutoflightMode::Approach};
    }
    static AutoflightOrder heading(int degrees) { return {AutoflightKind::Heading, degrees, false, AutoflightMode::Approach}; }
    static AutoflightOrder speed(int knots) { return {AutoflightKind::Speed, knots, false, AutoflightMode::Approach}; }
    static AutoflightOrder mach(int hundredths) { return {AutoflightKind::Mach, hundredths, false, AutoflightMode::Approach}; }
    static AutoflightOrder verticalSpeed(int feetPerMinute) {
        return {AutoflightKind::VerticalSpeed, feetPerMinute, false, AutoflightMode::Approach};
    }
    static AutoflightOrder ofMode(AutoflightMode mode) { return {AutoflightKind::Mode, 0, false, mode}; }
};

/** Limits of the values that can be ordered (the same on both aircraft) */
namespace autoflight {

inline constexpr int MIN_ALTITUDE = 0;
inline constexpr int MAX_ALTITUDE = 49000;
inline constexpr int ALTITUDE_STEP = 100;
inline constexpr int MAX_HEADING = 360;
inline constexpr int MIN_SPEED = 100;
inline constexpr int MAX_SPEED = 399;
/** Mach in hundredths: .10 to .99 */
inline constexpr int MIN_MACH = 10;
inline constexpr int MAX_MACH = 99;
inline constexpr int MAX_VERTICAL_SPEED = 6000;
inline constexpr int VERTICAL_SPEED_STEP = 100;

/** The value is inside the limits of its kind ("" if so, otherwise why not, for the log) */
[[nodiscard]] inline std::string rangeError(const AutoflightOrder& order) {
    const auto text = [](int value) { return std::to_string(value); };
    switch (order.kind) {
        case AutoflightKind::Altitude:
            if (order.value < MIN_ALTITUDE || order.value > MAX_ALTITUDE) {
                return "altitude " + text(order.value) + " is out of range (0 to 49000 ft)";
            }
            if (order.value % ALTITUDE_STEP != 0) {
                return "altitude " + text(order.value) + " is not a multiple of 100 ft";
            }
            break;
        case AutoflightKind::Heading:
            if (order.value < 0 || order.value > MAX_HEADING) {
                return "heading " + text(order.value) + " is out of range (0 to 360)";
            }
            break;
        case AutoflightKind::Speed:
            if (order.value < MIN_SPEED || order.value > MAX_SPEED) {
                return "speed " + text(order.value) + " is out of range (100 to 399 kt)";
            }
            break;
        case AutoflightKind::Mach:
            if (order.value < MIN_MACH || order.value > MAX_MACH) {
                return "mach ." + text(order.value) + " is out of range (.10 to .99)";
            }
            break;
        case AutoflightKind::VerticalSpeed:
            if (order.value < -MAX_VERTICAL_SPEED || order.value > MAX_VERTICAL_SPEED) {
                return "vertical speed " + text(order.value) + " is out of range (-6000 to +6000 ft/min)";
            }
            if (order.value % VERTICAL_SPEED_STEP != 0) {
                return "vertical speed " + text(order.value) + " is not a multiple of 100 ft/min";
            }
            break;
        case AutoflightKind::Mode: break;
    }
    return {};
}

}  // namespace autoflight

/**
 * What an aircraft module makes of an order: the gestures to set it, or why it cannot. `gestures` empty and `accepted`
 * true: the panel already shows what was ordered (nothing to do).
 */
struct AutoflightPlan {
    bool accepted = false;
    /** Why not, for the log and the panel */
    std::string reason;
    Gestures gestures;

    static AutoflightPlan reject(std::string reason) { return {false, std::move(reason), {}}; }
    static AutoflightPlan perform(Gestures gestures) { return {true, {}, std::move(gestures)}; }
};

}  // namespace vc::domain
