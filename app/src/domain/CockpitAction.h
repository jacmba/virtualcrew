#pragma once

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
    };

    Kind kind = Kind::KeyEvent;
    std::string name;
    double value = 0.0;
    /** Second parameter of the key events which need it */
    double value2 = 0.0;

    static CockpitAction setVariable(std::string name, double value) {
        return {Kind::SetVariable, std::move(name), value, 0.0};
    }
    static CockpitAction keyEvent(std::string name, double value = 0.0, double value2 = 0.0) {
        return {Kind::KeyEvent, std::move(name), value, value2};
    }
    static CockpitAction inputEvent(std::string name, double value) {
        return {Kind::InputEvent, std::move(name), value, 0.0};
    }

    bool operator==(const CockpitAction&) const = default;
};

using CockpitActions = std::vector<CockpitAction>;

}  // namespace vc::domain
