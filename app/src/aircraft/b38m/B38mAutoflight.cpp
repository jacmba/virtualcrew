#include "B38mAutoflight.h"

#include <cmath>

#include "B38mControls.h"
#include "B38mVariables.h"

namespace vc::b38m {

using domain::AutoflightKind;
using domain::AutoflightMode;
using domain::AutoflightOrder;
using domain::AutoflightPlan;
using domain::CockpitAction;
using domain::Gestures;
using domain::oneGesture;
using domain::VariableReader;

namespace {

/** Limits of the speed selector of the 737 (the behaviour clamps to them) */
constexpr int MIN_IAS = 100;
constexpr int MAX_IAS = 340;
constexpr int MIN_MACH = 60;
constexpr int MAX_MACH = 82;
constexpr int MIN_VERTICAL_SPEED = -7900;
constexpr int MAX_VERTICAL_SPEED = 6000;

std::string eventName(std::string_view variable) {
    return std::string(variable.substr(2));
}

Gestures inputEvent(std::string_view variable, double value) {
    return oneGesture({CockpitAction::inputEvent(eventName(variable), value)});
}

void append(Gestures& target, Gestures more) {
    target.insert(target.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
}

bool near(double a, double b, double tolerance) {
    return !std::isnan(a) && std::abs(a - b) <= tolerance;
}

/** Degrees apart on the compass */
double circularDifference(double a, double b) {
    double difference = std::fmod(std::abs(a - b), 360.0);
    return difference > 180.0 ? 360.0 - difference : difference;
}

/** The speed display: 1 Mach, 0 IAS, nullopt if it cannot be read */
std::optional<bool> displayInMach(const VariableReader& aircraft) {
    const double value = aircraft.read(var::SpeedInMach);
    if (std::isnan(value)) {
        return std::nullopt;
    }
    return value > 0.5;
}

AutoflightPlan button(std::string_view variable) {
    return AutoflightPlan::perform(controls::pushButton(variable));
}

AutoflightPlan modePlan(AutoflightMode mode, bool correction) {
    if (correction) {
        return AutoflightPlan::perform({});
    }
    switch (mode) {
        case AutoflightMode::Lnav: return button(var::Lnav);
        case AutoflightMode::Vnav: return button(var::McpVnav);
        case AutoflightMode::LevelChange: return button(var::McpLevelChange);
        case AutoflightMode::HeadingSelect:
        case AutoflightMode::SelectedHeading: return button(var::McpHeadingSelect);
        case AutoflightMode::VerticalSpeedMode: return button(var::McpVerticalSpeedButton);
        case AutoflightMode::Approach: return button(var::McpApproach);
        case AutoflightMode::Localizer: return button(var::McpVorLoc);
        case AutoflightMode::AutopilotOn: {
            // the DISENGAGE bar up first, then CMD A
            auto gestures = inputEvent(var::McpDisengage, 0);
            append(gestures, controls::pushButton(var::McpCommandA));
            return AutoflightPlan::perform(std::move(gestures));
        }
        case AutoflightMode::AutopilotOff: return AutoflightPlan::perform(inputEvent(var::McpDisengage, 1));
        case AutoflightMode::AutothrottleOn: return AutoflightPlan::perform(controls::autothrottle(true));
        case AutoflightMode::AutothrottleOff: return AutoflightPlan::perform(controls::autothrottle(false));
        case AutoflightMode::Autopilot1On:
        case AutoflightMode::Autopilot1Off:
        case AutoflightMode::Autopilot2On:
        case AutoflightMode::Autopilot2Off:
            return AutoflightPlan::reject("the 737 has CMD A and CMD B, say \"command a\" or \"autopilot on\"");
        case AutoflightMode::ManagedSpeed:
        case AutoflightMode::SelectedSpeed:
        case AutoflightMode::ManagedHeading:
        case AutoflightMode::ManagedAltitude:
        case AutoflightMode::OpenClimb:
        case AutoflightMode::OpenDescent:
        case AutoflightMode::Expedite:
            return AutoflightPlan::reject("this mode is not on the MCP of the 737");
    }
    return AutoflightPlan::reject("mode not supported");
}

}  // namespace

AutoflightPlan planAutoflight(const AutoflightOrder& order, const VariableReader& aircraft, bool correction) {
    if (auto error = domain::autoflight::rangeError(order); !error.empty()) {
        return AutoflightPlan::reject(std::move(error));
    }
    switch (order.kind) {
        case AutoflightKind::Altitude:
            if (near(aircraft.read(var::SelectedAltitude), order.value, 0.5)) {
                return AutoflightPlan::perform({});
            }
            return AutoflightPlan::perform(oneGesture(controls::mcpAltitude(order.value)));
        case AutoflightKind::Heading: {
            const int degrees = order.value % 360;
            if (const double bug = aircraft.read(var::HeadingBug);
                !std::isnan(bug) && circularDifference(bug, degrees) < 0.5) {
                return AutoflightPlan::perform({});
            }
            return AutoflightPlan::perform(oneGesture(controls::headingBug(degrees)));
        }
        case AutoflightKind::Speed: {
            if (order.value < MIN_IAS || order.value > MAX_IAS) {
                return AutoflightPlan::reject("the speed selector of the 737 goes from 100 to 340 kt");
            }
            const auto mach = displayInMach(aircraft);
            Gestures gestures;
            if (mach.value_or(false)) {
                if (!correction) {
                    append(gestures, controls::pushButton(var::McpChangeover));  // IAS display first
                }
            } else if (near(aircraft.read(var::SelectedSpeed), order.value, 0.5)) {
                return AutoflightPlan::perform({});
            }
            append(gestures, inputEvent(var::McpSpeed, order.value));
            return AutoflightPlan::perform(std::move(gestures));
        }
        case AutoflightKind::Mach: {
            if (order.value < MIN_MACH || order.value > MAX_MACH) {
                return AutoflightPlan::reject("the speed selector of the 737 goes from Mach .60 to .82");
            }
            const auto mach = displayInMach(aircraft);
            if (!mach) {
                return AutoflightPlan::reject("the IAS/MACH display of the MCP cannot be read");
            }
            Gestures gestures;
            if (*mach) {
                if (near(aircraft.read(var::SelectedMach) * 100.0, order.value, 0.5)) {
                    return AutoflightPlan::perform({});
                }
            } else if (!correction) {
                append(gestures, controls::pushButton(var::McpChangeover));  // Mach display first
            }
            append(gestures, inputEvent(var::McpSpeed, order.value));
            return AutoflightPlan::perform(std::move(gestures));
        }
        case AutoflightKind::VerticalSpeed: {
            if (order.value < MIN_VERTICAL_SPEED || order.value > MAX_VERTICAL_SPEED) {
                return AutoflightPlan::reject("the vertical speed selector of the 737 goes from -7900 to +6000");
            }
            Gestures gestures;
            if (!near(aircraft.read(var::SelectedVerticalSpeed), order.value, 0.5)) {
                append(gestures, inputEvent(var::McpVerticalSpeed, order.value));
            }
            if (!correction) {
                append(gestures, controls::pushButton(var::McpVerticalSpeedButton));  // V/S mode
            }
            return AutoflightPlan::perform(std::move(gestures));
        }
        case AutoflightKind::Mode: return modePlan(order.mode, correction);
    }
    return AutoflightPlan::reject("order not supported");
}

}  // namespace vc::b38m
