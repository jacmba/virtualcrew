#include "B38mControls.h"

#include <algorithm>
#include <cmath>

#include "B38mVariables.h"
#include "domain/Crew.h"

namespace vc::b38m {

using domain::CockpitAction;
using domain::CockpitActions;
using domain::VariableReader;

namespace {

/** Range of the FLAPS_SET key event */
constexpr double FLAPS_SET_MAX = 16383.0;
/** Thrust lever position of the takeoff and go-around thrust, in percent */
constexpr double TAKEOFF_THRUST_LEVER = 85.0;
/** N2 of a running engine, in percent */
constexpr double RUNNING_N2 = 50.0;

constexpr int FLAPS_DEGREES[] = {0, 1, 2, 5, 10, 15, 25, 30, 40};

}  // namespace

int flaps::indexOf(double degrees) {
    for (int i = 0; i <= Forty; ++i) {
        if (std::abs(FLAPS_DEGREES[i] - degrees) < 0.5) {
            return i;
        }
    }
    return -1;
}

int flaps::degreesOf(int index) {
    return FLAPS_DEGREES[std::clamp(index, 0, static_cast<int>(Forty))];
}

namespace controls {

CockpitActions gearUp() {
    return {CockpitAction::keyEvent("GEAR_UP")};
}

CockpitActions gearDown() {
    return {CockpitAction::keyEvent("GEAR_DOWN")};
}

CockpitActions flaps(int index) {
    const int clamped = std::clamp(index, 0, static_cast<int>(flaps::Forty));
    return {CockpitAction::keyEvent("FLAPS_SET", std::round(FLAPS_SET_MAX * clamped / flaps::Forty))};
}

CockpitActions speedbrakeArm(bool armed) {
    return {CockpitAction::keyEvent(armed ? "SPOILERS_ARM_ON" : "SPOILERS_ARM_OFF")};
}

CockpitActions landingLights(bool on) {
    return {CockpitAction::keyEvent("LANDING_LIGHTS_SET", on ? 1.0 : 0.0)};
}

CockpitActions taxiLight(bool on) {
    return {CockpitAction::keyEvent("TAXI_LIGHTS_SET", on ? 1.0 : 0.0)};
}

CockpitActions strobeLights(bool on) {
    return {CockpitAction::keyEvent("STROBES_SET", on ? 1.0 : 0.0)};
}

CockpitActions probeHeat(bool on) {
    return {CockpitAction::keyEvent("PITOT_HEAT_SET", on ? 1.0 : 0.0)};
}

CockpitActions apuStart() {
    return {CockpitAction::keyEvent("APU_STARTER")};
}

CockpitActions transponderTaRa(bool on) {
    // TODO(b38m): the TCAS mode selector of the Asobo 737 is an input event; the transponder state is used meanwhile
    return {CockpitAction::setVariable(std::string(var::Transponder), on ? 4.0 : 1.0)};
}

}  // namespace controls

namespace state {

bool onGround(const VariableReader& aircraft) {
    return aircraft.isOn(var::OnGround);
}

bool airborne(const VariableReader& aircraft) {
    return !aircraft.isOn(var::OnGround);
}

double ias(const VariableReader& aircraft) {
    const double value = aircraft.read(var::IndicatedAirspeed);
    return std::isnan(value) ? 0.0 : value;
}

int flapsIndex(const VariableReader& aircraft) {
    const double value = aircraft.read(var::FlapsHandleIndex);
    return std::isnan(value) ? 0 : static_cast<int>(std::lround(value));
}

bool gearDown(const VariableReader& aircraft) {
    return aircraft.isOn(var::GearHandleDown);
}

bool engineRunning(const VariableReader& aircraft, int engine) {
    const auto combustion = engine == 1 ? var::Engine1Combustion : var::Engine2Combustion;
    const auto n2 = engine == 1 ? var::Engine1N2 : var::Engine2N2;
    const double n2Value = aircraft.read(n2);
    return aircraft.isOn(combustion) && (std::isnan(n2Value) || n2Value >= RUNNING_N2);
}

bool bothEnginesRunning(const VariableReader& aircraft) {
    return engineRunning(aircraft, 1) && engineRunning(aircraft, 2);
}

bool enginesShutDown(const VariableReader& aircraft) {
    return !aircraft.isOn(var::Engine1Combustion) && !aircraft.isOn(var::Engine2Combustion);
}

bool starting(const VariableReader& aircraft) {
    return aircraft.isOn(var::Engine1Starter) || aircraft.isOn(var::Engine2Starter);
}

bool takeoffThrust(const VariableReader& aircraft) {
    return aircraft.read(var::Throttle1) >= TAKEOFF_THRUST_LEVER && aircraft.read(var::Throttle2) >= TAKEOFF_THRUST_LEVER;
}

bool hasValue(const VariableReader& aircraft, std::string_view name) {
    const double value = aircraft.read(name);
    return !std::isnan(value) && value > 0.0;
}

bool ssrPolicyIvao(const VariableReader& aircraft) {
    return aircraft.read(var::SsrPolicy) == 1.0;
}

int briefedTakeoffFlaps(const VariableReader& aircraft) {
    const int index = flaps::indexOf(
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::TakeoffFlaps)));
    return index > flaps::Up && index <= flaps::TwentyFive ? index : flaps::Five;
}

int briefedLandingFlaps(const VariableReader& aircraft) {
    const int index = flaps::indexOf(
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, briefed::LandingFlaps)));
    return index >= flaps::Fifteen ? index : flaps::Thirty;
}

}  // namespace state

}  // namespace vc::b38m
