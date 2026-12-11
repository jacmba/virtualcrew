#include "A32xAutoflight.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "A32xVariables.h"

namespace vc::a32x {

using domain::AutoflightKind;
using domain::AutoflightMode;
using domain::AutoflightOrder;
using domain::AutoflightPlan;
using domain::CockpitAction;
using domain::CockpitActions;
using domain::Gesture;
using domain::Gestures;
using domain::VariableReader;

namespace {

constexpr int MIN_ALTITUDE = 100;

bool known(double value) {
    return !std::isnan(value);
}

bool lit(const VariableReader& aircraft, std::string_view lamp) {
    const double value = aircraft.read(lamp);
    return known(value) && value > 0.5;
}

/** Steps of an encoder, in writes of at most ENCODER_CHUNK counts */
void step(CockpitActions& primitives, std::string_view encoder, int counts) {
    while (counts != 0) {
        const int chunk = std::clamp(counts, -ENCODER_CHUNK, ENCODER_CHUNK);
        primitives.push_back(CockpitAction::stepVariable(std::string(encoder), chunk));
        counts -= chunk;
    }
}

Gestures one(CockpitActions primitives) {
    if (primitives.empty()) {
        return {};
    }
    return {Gesture{std::move(primitives), std::nullopt}};
}

/** Push (managed) of a knob: the counter goes down, pull (selected, open) up. Unverified direction */
CockpitAction pull(std::string_view knob) {
    return CockpitAction::stepVariable(std::string(knob), 1.0);
}

CockpitAction push(std::string_view knob) {
    return CockpitAction::stepVariable(std::string(knob), -1.0);
}

CockpitAction press(std::string_view button) {
    return CockpitAction::stepVariable(std::string(button), 1.0);
}

AutoflightPlan perform(CockpitActions primitives) {
    return AutoflightPlan::perform(one(std::move(primitives)));
}

/** Degrees to turn the knob by the short way, -179 to 180 */
int shortestTurn(double from, double to) {
    double difference = std::fmod(to - from, 360.0);
    if (difference > 180.0) {
        difference -= 360.0;
    } else if (difference <= -180.0) {
        difference += 360.0;
    }
    return static_cast<int>(std::lround(difference));
}

/** The Mach number the window shows, in hundredths: the fraction (.78) or the hundredths (78) as the variable gives it */
double machShown(double value) {
    return value > 0.0 && value < 2.0 ? value * 100.0 : value;
}

AutoflightPlan altitudePlan(const AutoflightOrder& order, const VariableReader& aircraft, bool correction) {
    if (order.value < MIN_ALTITUDE) {
        return AutoflightPlan::reject("the FCU altitude goes from 100 ft");
    }
    const double shown = aircraft.read(var::FcuAltitude);
    if (!known(shown)) {
        return AutoflightPlan::reject("the FCU altitude cannot be read");
    }
    const int deltaHundreds = (order.value - static_cast<int>(std::lround(shown / 100.0)) * 100) / 100;
    if (deltaHundreds == 0) {
        return AutoflightPlan::perform({});
    }
    CockpitActions primitives;
    const double scale = aircraft.read(var::AltitudeScale);
    if (!known(scale)) {
        step(primitives, var::EncoderAltitude, deltaHundreds);  // the switch is not touched: hundreds only
        return perform(std::move(primitives));
    }
    const int original = scale > 0.5 ? 1 : 0;
    int thousands = correction ? 0 : deltaHundreds / 10;
    int hundreds = deltaHundreds - thousands * 10;
    int current = original;
    const auto setScale = [&](int wanted) {
        if (current != wanted) {
            primitives.push_back(CockpitAction::setVariable(std::string(var::AltitudeScale), wanted));
            current = wanted;
        }
    };
    if (thousands != 0) {
        setScale(1);
        step(primitives, var::EncoderAltitude, thousands);
    }
    if (hundreds != 0) {
        setScale(0);
        step(primitives, var::EncoderAltitude, hundreds);
    }
    setScale(original);
    return perform(std::move(primitives));
}

AutoflightPlan headingPlan(const AutoflightOrder& order, const VariableReader& aircraft, bool correction) {
    const int target = order.value % 360;
    const bool managed = lit(aircraft, var::HeadingManaged);
    double shown = aircraft.read(var::FcuHeading);
    if (managed || !known(shown)) {
        shown = aircraft.read(var::Heading);  // a managed window has no value of its own: the knob starts from the compass
    }
    if (!known(shown)) {
        return AutoflightPlan::reject("the FCU heading cannot be read");
    }
    CockpitActions primitives;
    step(primitives, var::EncoderHeading, shortestTurn(shown, target));
    if (!correction || managed) {
        primitives.push_back(pull(var::KnobHeading));  // selected heading
    }
    return perform(std::move(primitives));
}

AutoflightPlan speedPlan(const AutoflightOrder& order, const VariableReader& aircraft, bool correction) {
    const bool inMach = lit(aircraft, var::MachMode);
    const bool managed = lit(aircraft, var::SpeedManaged);
    CockpitActions primitives;
    const bool mach = order.kind == AutoflightKind::Mach;
    double from = 0.0;
    const bool changesDisplay = inMach != mach && !correction;
    if (changesDisplay) {
        primitives.push_back(press(var::SpeedMach));
    }
    const double shown = aircraft.read(var::FcuSpeed);
    if (changesDisplay || managed || !known(shown) || inMach != mach) {
        // the window changes or has no value of its own: from what is flown
        from = mach ? aircraft.read(var::Mach) * 100.0 : aircraft.read(var::IndicatedAirspeed);
    } else {
        from = mach ? machShown(shown) : shown;
    }
    if (!known(from)) {
        return AutoflightPlan::reject(mach ? "the Mach number cannot be read" : "the airspeed cannot be read");
    }
    step(primitives, var::EncoderSpeed, order.value - static_cast<int>(std::lround(from)));
    if (!correction || managed) {
        primitives.push_back(pull(var::KnobSpeed));  // selected speed
    }
    return perform(std::move(primitives));
}

AutoflightPlan verticalSpeedPlan(const AutoflightOrder& order, const VariableReader& aircraft, bool correction) {
    const double dashed = aircraft.read(var::VerticalSpeedDashed);
    const bool notSelected = known(dashed) && dashed > 0.5;
    double shown = aircraft.read(var::FcuVerticalSpeed);
    if (notSelected || !known(shown)) {
        shown = std::round(aircraft.read(var::VerticalSpeed) / 100.0) * 100.0;
    }
    if (!known(shown)) {
        return AutoflightPlan::reject("the FCU vertical speed cannot be read");
    }
    CockpitActions primitives;
    step(primitives, var::EncoderVerticalSpeed, (order.value - static_cast<int>(std::lround(shown / 100.0)) * 100) / 100);
    if (!correction || notSelected) {
        primitives.push_back(pull(var::KnobVerticalSpeed));  // V/S mode
    }
    return perform(std::move(primitives));
}

/** The autopilot button `button` is pressed to reach `wanted` when its lamp says otherwise */
CockpitActions toggleTo(const VariableReader& aircraft, std::string_view lamp, std::string_view button, bool wanted) {
    return lit(aircraft, lamp) == wanted ? CockpitActions{} : CockpitActions{press(button)};
}

AutoflightPlan modePlan(AutoflightMode mode, const VariableReader& aircraft, bool correction) {
    if (correction) {
        return AutoflightPlan::perform({});
    }
    switch (mode) {
        case AutoflightMode::Approach: return perform({press(var::Appr)});
        case AutoflightMode::Localizer: return perform({press(var::Loc)});
        case AutoflightMode::Expedite: return perform({press(var::Exped)});
        case AutoflightMode::AutopilotOn:
            if (lit(aircraft, var::LampAp1) || lit(aircraft, var::LampAp2)) {
                return AutoflightPlan::perform({});  // engaged already
            }
            return perform({press(var::Ap1)});
        case AutoflightMode::AutopilotOff: {
            CockpitActions primitives = toggleTo(aircraft, var::LampAp1, var::Ap1, false);
            const auto second = toggleTo(aircraft, var::LampAp2, var::Ap2, false);
            primitives.insert(primitives.end(), second.begin(), second.end());
            return perform(std::move(primitives));
        }
        case AutoflightMode::Autopilot1On: return perform(toggleTo(aircraft, var::LampAp1, var::Ap1, true));
        case AutoflightMode::Autopilot1Off: return perform(toggleTo(aircraft, var::LampAp1, var::Ap1, false));
        case AutoflightMode::Autopilot2On: return perform(toggleTo(aircraft, var::LampAp2, var::Ap2, true));
        case AutoflightMode::Autopilot2Off: return perform(toggleTo(aircraft, var::LampAp2, var::Ap2, false));
        case AutoflightMode::AutothrottleOn: return perform(toggleTo(aircraft, var::LampAthr, var::Athr, true));
        case AutoflightMode::AutothrottleOff: return perform(toggleTo(aircraft, var::LampAthr, var::Athr, false));
        case AutoflightMode::ManagedSpeed: return perform({push(var::KnobSpeed)});
        case AutoflightMode::SelectedSpeed: return perform({pull(var::KnobSpeed)});
        case AutoflightMode::ManagedHeading: return perform({push(var::KnobHeading)});
        case AutoflightMode::HeadingSelect:
        case AutoflightMode::SelectedHeading: return perform({pull(var::KnobHeading)});
        case AutoflightMode::ManagedAltitude: return perform({push(var::KnobAltitude)});
        case AutoflightMode::OpenClimb:
        case AutoflightMode::OpenDescent: return perform({pull(var::KnobAltitude)});
        case AutoflightMode::VerticalSpeedMode: return perform({pull(var::KnobVerticalSpeed)});
        case AutoflightMode::Lnav:
        case AutoflightMode::Vnav:
            return AutoflightPlan::reject("there is no LNAV or VNAV button on the A320: the managed modes are the push of the knobs");
        case AutoflightMode::LevelChange:
            return AutoflightPlan::reject("there is no LVL CHG on the A320: say open climb or open descent");
    }
    return AutoflightPlan::reject("mode not supported");
}

}  // namespace

AutoflightPlan planAutoflight(const AutoflightOrder& order, const VariableReader& aircraft, bool correction) {
    if (auto error = domain::autoflight::rangeError(order); !error.empty()) {
        return AutoflightPlan::reject(std::move(error));
    }
    switch (order.kind) {
        case AutoflightKind::Altitude: return altitudePlan(order, aircraft, correction);
        case AutoflightKind::Heading: return headingPlan(order, aircraft, correction);
        case AutoflightKind::Speed:
        case AutoflightKind::Mach: return speedPlan(order, aircraft, correction);
        case AutoflightKind::VerticalSpeed: return verticalSpeedPlan(order, aircraft, correction);
        case AutoflightKind::Mode: return modePlan(order.mode, aircraft, correction);
    }
    return AutoflightPlan::reject("order not supported");
}

}  // namespace vc::a32x
