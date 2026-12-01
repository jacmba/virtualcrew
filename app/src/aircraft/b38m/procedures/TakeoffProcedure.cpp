#include "TakeoffProcedure.h"

#include <cmath>

#include "aircraft/b38m/B38mVariables.h"

namespace vc::b38m {

using domain::CalloutStep;
using domain::CockpitAction;
using domain::OrderStep;
using domain::VariableReader;

namespace {

constexpr double EIGHTY_KNOTS = 80.0;
/** Radio altitude above which the climb is considered established, in feet */
constexpr double POSITIVE_RATE_RADIO_ALTITUDE = 20.0;
/** Margin above V1 to skip the call when the moment has passed, in knots */
constexpr double LATE_CALLOUT_MARGIN = 15.0;

double ias(const VariableReader& aircraft) {
    return aircraft.read(var::IndicatedAirspeed);
}

bool hasSpeed(const VariableReader& aircraft, std::string_view name) {
    const double value = aircraft.read(name);
    return !std::isnan(value) && value > 0.0;
}

bool airborne(const VariableReader& aircraft) {
    return !aircraft.isOn(var::OnGround);
}

}  // namespace

domain::Procedure takeoffProcedure() {
    domain::Procedure procedure;
    procedure.id = TAKEOFF_PROCEDURE_ID;

    procedure.steps.emplace_back(OrderStep{
        "announceTakeoff",
        [](const VariableReader& aircraft) { return aircraft.isOn(var::OnGround); },
        // the takeoff was started without the announcement, the crew goes on with the callouts
        [](const VariableReader& aircraft) { return ias(aircraft) >= 40.0; },
        "takeoff",
        {},
        std::nullopt,
        {},
    });
    procedure.steps.emplace_back(CalloutStep{
        "eightyKnots",
        [](const VariableReader& aircraft) { return ias(aircraft) >= EIGHTY_KNOTS; },
        [](const VariableReader& aircraft) { return airborne(aircraft); },
        "eightyKnots",
    });
    procedure.steps.emplace_back(CalloutStep{
        "v1",
        [](const VariableReader& aircraft) { return ias(aircraft) >= aircraft.read(var::V1); },
        [](const VariableReader& aircraft) {
            return !hasSpeed(aircraft, var::V1) || ias(aircraft) > aircraft.read(var::V1) + LATE_CALLOUT_MARGIN;
        },
        "v1",
    });
    procedure.steps.emplace_back(CalloutStep{
        "rotate",
        [](const VariableReader& aircraft) { return ias(aircraft) >= aircraft.read(var::VR); },
        [](const VariableReader& aircraft) { return !hasSpeed(aircraft, var::VR) || airborne(aircraft); },
        "rotate",
    });
    procedure.steps.emplace_back(CalloutStep{
        "positiveRate",
        [](const VariableReader& aircraft) {
            return airborne(aircraft) && aircraft.read(var::VerticalSpeed) > 0.0 &&
                   aircraft.read(var::RadioAltitude) > POSITIVE_RATE_RADIO_ALTITUDE;
        },
        {},
        "positiveRate",
    });
    procedure.steps.emplace_back(OrderStep{
        "gearUp",
        [](const VariableReader& aircraft) { return airborne(aircraft); },
        [](const VariableReader& aircraft) { return !aircraft.isOn(var::GearHandleDown); },
        "gearUp",
        [](const VariableReader&) { return std::optional<domain::PhraseId>("gearUp"); },
        std::nullopt,
        [](const VariableReader&) { return domain::CockpitActions{CockpitAction::keyEvent("GEAR_UP")}; },
    });
    procedure.steps.emplace_back(OrderStep{
        "flapsOne",
        [](const VariableReader& aircraft) { return airborne(aircraft); },
        [](const VariableReader& aircraft) { return aircraft.read(var::FlapsHandleIndex) <= flaps::One; },
        "flapsOne",
        [](const VariableReader&) { return std::optional<domain::PhraseId>("flapsOne"); },
        std::nullopt,
        [](const VariableReader&) {
            return domain::CockpitActions{CockpitAction::keyEvent("FLAPS_SET", 16383.0 * flaps::One / flaps::Forty)};
        },
    });
    procedure.steps.emplace_back(OrderStep{
        "flapsUp",
        [](const VariableReader& aircraft) { return airborne(aircraft); },
        [](const VariableReader& aircraft) { return aircraft.read(var::FlapsHandleIndex) == flaps::Up; },
        "flapsUp",
        [](const VariableReader&) { return std::optional<domain::PhraseId>("flapsUp"); },
        std::nullopt,
        [](const VariableReader&) { return domain::CockpitActions{CockpitAction::keyEvent("FLAPS_UP")}; },
    });

    procedure.abort = domain::Procedure::Abort{
        [](const VariableReader& aircraft, std::size_t) {
            return aircraft.isOn(var::OnGround) && (!hasSpeed(aircraft, var::V1) || ias(aircraft) < aircraft.read(var::V1));
        },
        "reject",
        {},
    };
    procedure.notApplicable = [](const VariableReader& aircraft) { return airborne(aircraft); };
    // a new takeoff after landing or a rejected takeoff, once back to taxi speed
    procedure.reset = [](const VariableReader& aircraft) {
        return aircraft.isOn(var::OnGround) && aircraft.read(var::GroundSpeed) < 30.0;
    };
    return procedure;
}

std::string orderLabel(const std::string& orderId) {
    if (orderId == "announceTakeoff") return "Takeoff";
    if (orderId == "gearUp") return "Gear up";
    if (orderId == "flapsOne") return "Flaps 1";
    if (orderId == "flapsUp") return "Flaps up";
    return orderId;
}

}  // namespace vc::b38m
