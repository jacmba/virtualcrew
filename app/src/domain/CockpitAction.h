#pragma once

#include <optional>
#include <string>
#include <vector>

namespace vc::domain {

/**
 * A primitive action of the pilot monitoring on the aircraft. Aircraft modules compose their cockpit controls from
 * these primitives, the simulator adapter executes them.
 */
struct CockpitAction {
    enum class Kind {
        /** Sets a variable, e.g. "L:SOME_SWITCH" */
        SetVariable,
        /** Triggers a key event (without the "K:" prefix), e.g. "GEAR_UP", "FLAPS_INCR" */
        KeyEvent,
        /** Sets an input event of the aircraft (without the "B:" prefix), e.g. "LIGHTING_LANDING_1" */
        InputEvent,
        /**
         * Steps a counter variable: writes its current value plus `value` (the Fenix momentary buttons count their presses,
         * its encoders their steps). The adapter reads the current value at the time of the action, so the variable must be
         * one the aircraft module subscribes to; an unwritten counter reads 0.
         */
        StepVariable,
    };

    Kind kind = Kind::KeyEvent;
    std::string name;
    double value = 0.0;
    /** Second parameter of the key events which need it */
    double value2 = 0.0;
    /** The primitive follows the previous one of the same gesture (set when the gesture is played, informative) */
    bool continuesGesture = false;

    static CockpitAction setVariable(std::string name, double value) {
        return {Kind::SetVariable, std::move(name), value, 0.0};
    }
    static CockpitAction keyEvent(std::string name, double value = 0.0, double value2 = 0.0) {
        return {Kind::KeyEvent, std::move(name), value, value2};
    }
    static CockpitAction inputEvent(std::string name, double value) {
        return {Kind::InputEvent, std::move(name), value, 0.0};
    }
    static CockpitAction stepVariable(std::string name, double delta = 1.0) {
        return {Kind::StepVariable, std::move(name), delta, 0.0};
    }

    bool operator==(const CockpitAction&) const = default;
};

using CockpitActions = std::vector<CockpitAction>;

/**
 * One movement of the hand on one control: a switch flipped, a selector turned, a guard opened, the switch moved and the
 * guard closed. Its primitive actions follow each other with GESTURE_STEP_MS between them.
 */
struct Gesture {
    CockpitActions primitives;
    /** Pause between the end of the previous gesture and this one; a human pause (400 to 700 ms) if not defined */
    std::optional<int> pauseBeforeMs;
};

/** The gestures of an item or an order, one after the other */
using Gestures = std::vector<Gesture>;

/** Time between the primitive actions of one gesture, in milliseconds */
constexpr int GESTURE_STEP_MS = 250;

/** The primitives as a single gesture */
inline Gestures oneGesture(CockpitActions primitives) {
    if (primitives.empty()) {
        return {};
    }
    return {Gesture{std::move(primitives), std::nullopt}};
}

/** Every primitive of every gesture, in order, without any timing */
inline CockpitActions flatten(const Gestures& gestures) {
    CockpitActions actions;
    for (const auto& gesture : gestures) {
        actions.insert(actions.end(), gesture.primitives.begin(), gesture.primitives.end());
    }
    return actions;
}

}  // namespace vc::domain
