#include "B38mControls.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

#include "B38mVariables.h"
#include "domain/Crew.h"

namespace vc::b38m {

using domain::CockpitAction;
using domain::CockpitActions;
using domain::Gesture;
using domain::Gestures;
using domain::oneGesture;
using domain::VariableReader;

namespace {

/** Range of the FLAPS_SET key event */
constexpr double FLAPS_SET_MAX = 16383.0;
/** Thrust lever position of the takeoff and go-around thrust, in percent */
constexpr double TAKEOFF_THRUST_LEVER = 85.0;
/** N2 of a running engine, in percent */
constexpr double RUNNING_N2 = 50.0;
/** The APU is running above this speed, in percent */
constexpr double APU_RUNNING_RPM = 95.0;

/** Pause between the fasten belts OFF and ON of the chime signal, in milliseconds */
constexpr int BELTS_CHIME_PAUSE_MS = 1000;  // two chimes heard, not one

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

CockpitAction gearAction(bool up) {
    return CockpitAction::keyEvent(up ? "GEAR_UP" : "GEAR_DOWN");
}

Gestures gearUp() {
    return oneGesture({gearAction(true)});
}

Gestures gearDown() {
    return oneGesture({gearAction(false)});
}

Gestures flaps(int index) {
    const int clamped = std::clamp(index, 0, static_cast<int>(flaps::Forty));
    return oneGesture({CockpitAction::keyEvent("FLAPS_SET", std::round(FLAPS_SET_MAX * clamped / flaps::Forty))});
}

namespace {

/** Name of an input event as executed: without the "B:" of the variable */
std::string eventName(std::string_view variable) {
    return std::string(variable.substr(2));
}

CockpitAction set(std::string_view variable, double value) {
    return CockpitAction::inputEvent(eventName(variable), value);
}

/** A gesture per switch */
Gestures separately(const CockpitActions& actions) {
    Gestures gestures;
    for (const auto& action : actions) {
        gestures.push_back(Gesture{{action}, std::nullopt});
    }
    return gestures;
}

void append(Gestures& gestures, Gestures more) {
    gestures.insert(gestures.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
}

}  // namespace

Gestures switches(std::initializer_list<std::string_view> variables, bool on) {
    CockpitActions actions;
    for (const auto variable : variables) {
        actions.push_back(set(variable, on ? 0.0 : 1.0));  // inverted: 0 ON, 1 OFF
    }
    return separately(actions);
}

Gestures selector(std::string_view variable, int position) {
    return oneGesture({set(variable, position)});
}

Gestures speedbrakeArm(bool armed) {
    return oneGesture({set(var::SpeedbrakeLever, armed ? speedbrake::Armed : speedbrake::Down)});
}

Gestures landingLights(bool on) {
    return switches({var::LandingLightLeft, var::LandingLightRight}, on);
}

Gestures taxiLight(bool on) {
    return switches({var::TaxiLight}, on);
}

Gestures wingLights(bool on) {
    return switches({var::WingLight}, on);
}

Gestures wheelWellLights(bool on) {
    return switches({var::WheelWellLight}, on);
}

Gestures positionLight(int position) {
    return selector(var::PositionLight, position);
}

Gestures runwayTurnoffLights(bool on) {
    return switches({var::RunwayTurnoffLeft, var::RunwayTurnoffRight}, on);
}

Gestures probeHeat(bool on) {
    return switches({var::ProbeHeatA, var::ProbeHeatB}, on);
}

Gestures windowHeat(bool on) {
    return switches({var::WindowHeatLeftSide, var::WindowHeatLeftForward, var::WindowHeatRightForward,
                     var::WindowHeatRightSide},
                    on);
}

Gestures engineHydraulicPumps(bool on) {
    return switches({var::HydEngine1Pump, var::HydEngine2Pump}, on);
}

Gestures electricHydraulicPumps(bool on) {
    return switches({var::HydElectric1Pump, var::HydElectric2Pump}, on);
}

Gestures battery(bool on) {
    // one gesture: the guard is opened, the switch moved and the guard closed
    CockpitActions actions{set(var::BatteryCover, cover::Open), set(var::Battery, on ? 0.0 : 1.0),
                           set(var::BatteryCover, cover::Closed)};
    return oneGesture(std::move(actions));
}

Gestures emergencyExitLights(int position) {
    CockpitActions actions{set(var::EmergencyExitLightsCover, cover::Open), set(var::EmergencyExitLights, position)};
    if (position == exitLights::Armed) {
        actions.push_back(set(var::EmergencyExitLightsCover, cover::Closed));
    }
    return oneGesture(std::move(actions));
}

Gestures groundPowerOn() {
    return selector(var::GroundPower, groundPower::On);
}

Gestures cabinPower(bool on) {
    return switches({var::CabinUtility, var::IfePassengerSeats}, on);
}

Gestures engineStartSwitches(int position) {
    return separately({set(var::EngineStartSwitch1, position), set(var::EngineStartSwitch2, position)});
}

Gestures engineStartSwitch(int engine, int position) {
    return oneGesture({set(engine == 1 ? var::EngineStartSwitch1 : var::EngineStartSwitch2, position)});
}

Gestures antiIce(int setting) {
    auto gestures = switches({var::EngineAntiIce1, var::EngineAntiIce2}, setting >= b38m::antiIce::Engine);
    append(gestures, switches({var::WingAntiIce}, setting >= b38m::antiIce::EngineAndWing));
    return gestures;
}

Gestures irs(int position) {
    return separately({set(var::IrsLeft, position), set(var::IrsRight, position)});
}

Gestures pressurization(int flightAltitude, int landingAltitude) {
    return separately({set(var::FlightAltitude, flightAltitude), set(var::LandingAltitude, landingAltitude)});
}

Gestures apuStart() {
    return selector(var::ApuSwitch, apu::Start);
}

Gestures apuOff() {
    return selector(var::ApuSwitch, apu::Off);
}

Gestures autobrake(int position) {
    return selector(var::Autobrake, std::clamp(position, b38m::autobrake::Rto, b38m::autobrake::Max));
}

Gestures transponderOn() {
    // the transponder replies with the altitude (XPNDR, the TCAS off) and the mode goes ON, in one gesture
    return oneGesture({set(var::XpdrOperatingMode, xpdr::Xpndr), set(var::XpdrMode, xpdr::On)});
}

Gestures transponderStandby() {
    // only the mode: the operating mode (the TCAS) is the business of tcas()
    return selector(var::XpdrMode, xpdr::Standby);
}

Gestures tcas(bool taRa) {
    // TA/RA, or back to XPNDR (the TCAS off, the transponder keeps replying with the altitude when it is ON)
    return selector(var::XpdrOperatingMode, taRa ? xpdr::TaRa : xpdr::Xpndr);
}

Gestures transponderPreflight() {
    return separately({set(var::XpdrMode, xpdr::Standby), set(var::TcasOrientation, xpdr::Normal),
                       set(var::XpdrOperatingMode, xpdr::Xpndr)});
}

Gestures yawDamper(bool on) {
    return switches({var::YawDamper}, on);
}

Gestures passengerSign(std::string_view variable, int position) {
    return selector(variable, position);
}

Gestures logoLight(bool on) {
    return switches({var::LogoLight}, on);
}

Gestures centerFuelPumps(bool on) {
    return switches({var::FuelPumpCenterLeft, var::FuelPumpCenterRight}, on);
}

Gestures wingFuelPumps(bool on) {
    return switches({var::FuelPumpForward1, var::FuelPumpAft1, var::FuelPumpForward2, var::FuelPumpAft2}, on);
}

Gestures allFuelPumps(bool on) {
    auto gestures = wingFuelPumps(on);
    append(gestures, centerFuelPumps(on));
    return gestures;
}

Gestures flightDirector(domain::Seat seat, bool on) {
    // not inverted: 0 OFF, 1 ON
    return selector(seat == domain::Seat::Captain ? var::FlightDirector1 : var::FlightDirector2,
                    on ? fcc::On : fcc::Off);
}

Gestures firstOfficerCourse(int degrees) {
    return selector(var::Course2, degrees);
}

Gestures autothrottle(bool on) {
    return selector(var::Autothrottle, on ? fcc::On : fcc::Off);
}

Gestures minimumsReset() {
    return oneGesture({set(var::EfisMinimumsReset2, test::Pushed), set(var::EfisMinimumsReset2, test::Released)});
}

Gestures vorAdfPointers(domain::Seat seat, int position) {
    return seat == domain::Seat::Captain
               ? separately({set(var::VorAdf1Captain, position), set(var::VorAdf2Captain, position)})
               : separately({set(var::VorAdf1FirstOfficer, position), set(var::VorAdf2FirstOfficer, position)});
}

Gestures pushButton(std::string_view variable) {
    return oneGesture({set(variable, test::Pushed), set(variable, test::Released)});
}

Gestures recall() {
    return oneGesture({set(var::Recall2, test::Pushed), set(var::Recall2, test::Released)});
}

Gestures weatherRadar(int position) {
    return selector(var::WeatherRadarTest, position);
}

Gestures recircFans(bool on) {
    return switches({var::RecircFan1, var::RecircFan2}, on);
}

Gestures packs(int position) {
    return separately({set(var::LeftPack, position), set(var::RightPack, position)});
}

Gestures leftPack(int position) {
    return selector(var::LeftPack, position);
}

Gestures rightPack(int position) {
    return selector(var::RightPack, position);
}

Gestures isolationValve(int position) {
    return selector(var::IsolationValve, position);
}

Gestures engineBleeds(bool on) {
    return switches({var::EngineBleed1, var::EngineBleed2}, on);
}

Gestures apuBleed(bool on) {
    return switches({var::ApuBleed}, on);
}

Gestures generatorOn(std::string_view variable) {
    return oneGesture({set(variable, generator::On), set(variable, generator::Neutral)});
}

Gestures fastenBeltsChime() {
    // OFF, a short pause, ON
    Gestures gestures = selector(var::FastenBelts, passengerSign::Off);
    auto on = selector(var::FastenBelts, passengerSign::On);
    on.front().pauseBeforeMs = BELTS_CHIME_PAUSE_MS;
    append(gestures, std::move(on));
    return gestures;
}

CockpitActions mcpAltitude(int feet) {
    return {set(var::McpAltitude, feet)};
}

CockpitActions headingBug(int degrees) {
    return {CockpitAction::keyEvent("HEADING_BUG_SET", degrees)};
}

Gestures altimeters(double hectopascals) {
    // KOHLSMAN_SET takes millibars * 16, the second parameter is the index of the altimeter
    const double value = std::round(hectopascals * 16.0);
    return separately({CockpitAction::keyEvent("KOHLSMAN_SET", value, 1.0), CockpitAction::keyEvent("KOHLSMAN_SET", value, 2.0)});
}

CockpitActions fmcLegsPage(domain::Seat seat) {
    return {CockpitAction::inputEvent(seat == domain::Seat::Captain ? "FMC_EV_LEGS_1" : "FMC_EV_LEGS_2", 1.0)};
}

}  // namespace controls

namespace state {

bool onGround(const VariableReader& aircraft) {
    return aircraft.isOn(var::OnGround);
}

bool anyDoorOpen(const VariableReader& aircraft) {
    for (const auto door : var::DoorOpen) {
        const double open = aircraft.read(door);
        if (!std::isnan(open) && open > 0.0) {
            return true;
        }
    }
    return false;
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

bool thrustLeversAbove(const VariableReader& aircraft, double percent) {
    return aircraft.read(var::Throttle1) >= percent && aircraft.read(var::Throttle2) >= percent;
}

namespace {

/** A takeoff speed: briefed first, then the aircraft's variable */
std::optional<double> takeoffSpeed(const VariableReader& aircraft, const std::string& briefedField,
                                   std::string_view variable) {
    const double briefedValue =
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefedField));
    if (!std::isnan(briefedValue) && briefedValue > 0.0) {
        return briefedValue;
    }
    const double value = aircraft.read(variable);
    return std::isnan(value) || value <= 0.0 ? std::nullopt : std::optional(value);
}

}  // namespace

std::optional<double> v1(const VariableReader& aircraft) {
    return takeoffSpeed(aircraft, "v1", var::V1);
}

std::optional<double> vr(const VariableReader& aircraft) {
    return takeoffSpeed(aircraft, "vr", var::VR);
}

bool hasValue(const VariableReader& aircraft, std::string_view name) {
    const double value = aircraft.read(name);
    return !std::isnan(value) && value > 0.0;
}

bool ssrPolicyIvao(const VariableReader& aircraft) {
    return aircraft.read(var::SsrPolicy) == 1.0;
}

std::optional<int> briefedInitialAltitude(const VariableReader& aircraft) {
    const double value =
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::InitialAltitude));
    return std::isnan(value) || value <= 0.0 ? std::nullopt : std::optional(static_cast<int>(std::lround(value)));
}

std::optional<int> briefedRunwayHeading(const VariableReader& aircraft) {
    const double value =
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::RunwayHeading));
    return std::isnan(value) || value <= 0.0 ? std::nullopt : std::optional(static_cast<int>(std::lround(value)));
}

std::optional<double> briefedQnh(const VariableReader& aircraft) {
    const double value = aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::Qnh));
    return std::isnan(value) || value <= 0.0 ? std::nullopt : std::optional(value);
}

bool mcpAltitudeSet(const VariableReader& aircraft) {
    const auto altitude = briefedInitialAltitude(aircraft);
    return !altitude || std::abs(aircraft.read(var::SelectedAltitude) - *altitude) < 1.0;
}

bool headingBugSet(const VariableReader& aircraft) {
    const auto heading = briefedRunwayHeading(aircraft);
    if (!heading) {
        return true;
    }
    const double difference = std::fmod(std::abs(aircraft.read(var::HeadingBug) - *heading), 360.0);
    return difference < 1.0 || difference > 359.0;
}

bool altimetersSet(const VariableReader& aircraft) {
    const auto qnh = briefedQnh(aircraft);
    return !qnh || (std::abs(aircraft.read(var::Qnh) - *qnh) < 0.5 &&
                    std::abs(aircraft.read(var::QnhFirstOfficer) - *qnh) < 0.5);
}

bool lastFlight(const VariableReader& aircraft) {
    return aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, briefed::LastFlight)) > 0.5;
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

std::optional<double> briefedMinimums(const VariableReader& aircraft) {
    const double read = aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, "minimums"));
    return std::isnan(read) || read <= 0.0 ? std::nullopt : std::optional(read);
}

bool switchesOn(const VariableReader& aircraft, std::initializer_list<std::string_view> variables) {
    return std::all_of(variables.begin(), variables.end(),
                       [&aircraft](std::string_view variable) { return aircraft.read(variable) == 0.0; });
}

bool switchesOff(const VariableReader& aircraft, std::initializer_list<std::string_view> variables) {
    return std::all_of(variables.begin(), variables.end(),
                       [&aircraft](std::string_view variable) { return aircraft.read(variable) == 1.0; });
}

int selector(const VariableReader& aircraft, std::string_view variable) {
    const double value = aircraft.read(variable);
    return std::isnan(value) ? -1 : static_cast<int>(std::lround(value));
}

int positionLight(const VariableReader& aircraft) {
    return selector(aircraft, var::PositionLight);
}

bool landingLightsOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::LandingLightLeft, var::LandingLightRight});
}

bool landingLightsOff(const VariableReader& aircraft) {
    return switchesOff(aircraft, {var::LandingLightLeft, var::LandingLightRight});
}

bool taxiLightOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::TaxiLight});
}

bool taxiLightOff(const VariableReader& aircraft) {
    return switchesOff(aircraft, {var::TaxiLight});
}

bool probeHeatOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::ProbeHeatA, var::ProbeHeatB});
}

bool probeHeatOff(const VariableReader& aircraft) {
    return switchesOff(aircraft, {var::ProbeHeatA, var::ProbeHeatB});
}

bool windowHeatOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::WindowHeatLeftSide, var::WindowHeatLeftForward, var::WindowHeatRightForward,
                                 var::WindowHeatRightSide});
}

bool windowHeatOff(const VariableReader& aircraft) {
    return switchesOff(aircraft, {var::WindowHeatLeftSide, var::WindowHeatLeftForward, var::WindowHeatRightForward,
                                  var::WindowHeatRightSide});
}

bool irsAt(const VariableReader& aircraft, int position) {
    return selector(aircraft, var::IrsLeft) == position && selector(aircraft, var::IrsRight) == position;
}

bool batteryOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::Battery});
}

bool cabinPowerOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::CabinUtility, var::IfePassengerSeats});
}

bool engineStartSwitchesAt(const VariableReader& aircraft, int position) {
    return selector(aircraft, var::EngineStartSwitch1) == position &&
           selector(aircraft, var::EngineStartSwitch2) == position;
}

bool engineStartSwitchAt(const VariableReader& aircraft, int engine, int position) {
    return selector(aircraft, engine == 1 ? var::EngineStartSwitch1 : var::EngineStartSwitch2) == position;
}

bool engineStarted(const VariableReader& aircraft, int engine) {
    const auto starter = engine == 1 ? var::Engine1Starter : var::Engine2Starter;
    return engineRunning(aircraft, engine) || aircraft.isOn(starter) ||
           engineStartSwitchAt(aircraft, engine, ignition::Ground);
}

bool engineStable(const VariableReader& aircraft, int engine) {
    const auto starter = engine == 1 ? var::Engine1Starter : var::Engine2Starter;
    return engineRunning(aircraft, engine) && !aircraft.isOn(starter);
}

int briefedStartSequence(const VariableReader& aircraft) {
    const double value =
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::StartSequence));
    return !std::isnan(value) && std::lround(value) == startSequence::OneThenTwo ? startSequence::OneThenTwo
                                                                                 : startSequence::TwoThenOne;
}

int antiIce(const VariableReader& aircraft) {
    const bool engines = switchesOn(aircraft, {var::EngineAntiIce1, var::EngineAntiIce2});
    const bool enginesOff = switchesOff(aircraft, {var::EngineAntiIce1, var::EngineAntiIce2});
    const bool wing = switchesOn(aircraft, {var::WingAntiIce});
    const bool wingOff = switchesOff(aircraft, {var::WingAntiIce});
    if (enginesOff && wingOff) return b38m::antiIce::Off;
    if (engines && wingOff) return b38m::antiIce::Engine;
    if (engines && wing) return b38m::antiIce::EngineAndWing;
    return -1;
}

int briefedAntiIce(const VariableReader& aircraft) {
    const double value = aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::AntiIce));
    return std::isnan(value) ? b38m::antiIce::Off
                             : std::clamp(static_cast<int>(std::lround(value)), b38m::antiIce::Off,
                                          b38m::antiIce::EngineAndWing);
}

bool transponderOn(const VariableReader& aircraft) {
    return selector(aircraft, var::XpdrMode) == xpdr::On && selector(aircraft, var::XpdrOperatingMode) != xpdr::AltOff;
}

bool tcasTaRa(const VariableReader& aircraft) {
    return selector(aircraft, var::XpdrOperatingMode) == xpdr::TaRa;
}

bool tcasActive(const VariableReader& aircraft) {
    const int mode = selector(aircraft, var::XpdrOperatingMode);
    return mode == xpdr::TaOnly || mode == xpdr::TaRa;
}

bool transponderStandby(const VariableReader& aircraft) {
    return selector(aircraft, var::XpdrMode) == xpdr::Standby;
}

std::optional<int> briefedFlightAltitude(const VariableReader& aircraft) {
    const double value =
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::CruiseAltitude));
    return std::isnan(value) || value <= 0.0 ? std::nullopt : std::optional(static_cast<int>(std::lround(value)));
}

std::optional<int> briefedLandingAltitude(const VariableReader& aircraft) {
    const double value =
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::LandingElevation));
    return std::isnan(value) ? std::nullopt : std::optional(static_cast<int>(std::lround(value)));
}

bool pressurizationSet(const VariableReader& aircraft) {
    const auto flight = briefedFlightAltitude(aircraft);
    const auto landing = briefedLandingAltitude(aircraft);
    return (!flight || selector(aircraft, var::FlightAltitude) == *flight) &&
           (!landing || selector(aircraft, var::LandingAltitude) == *landing);
}

bool apuOn(const VariableReader& aircraft) {
    const double value = aircraft.read(var::ApuSwitch);
    return value == apu::On || value == apu::Start;
}

bool apuRunning(const VariableReader& aircraft) {
    const double rpm = aircraft.read(var::ApuRpm);
    return !std::isnan(rpm) && rpm > APU_RUNNING_RPM;
}

bool packsAt(const VariableReader& aircraft, int position) {
    return selector(aircraft, var::LeftPack) == position && selector(aircraft, var::RightPack) == position;
}

double centerFuelGallons(const VariableReader& aircraft) {
    return aircraft.read(var::FuelCenterQuantity);
}

bool centerFuelAvailable(const VariableReader& aircraft) {
    const double gallons = centerFuelGallons(aircraft);
    return !std::isnan(gallons) && gallons > fuel::CenterMinGallons;
}

bool centerFuelEmpty(const VariableReader& aircraft) {
    const double gallons = centerFuelGallons(aircraft);
    return !std::isnan(gallons) && gallons < fuel::CenterEmptyGallons;
}

int briefedTakeoffPacks(const VariableReader& aircraft) {
    const double value = aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::TakeoffPacks));
    return !std::isnan(value) && std::lround(value) == takeoffPacks::Off ? takeoffPacks::Off : takeoffPacks::On;
}

bool night(const VariableReader& aircraft) {
    const double time = aircraft.read(var::TimeOfDay);
    return time == 2.0 || time == 3.0;
}

bool wingLightsOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::WingLight});
}

bool wingLightsOff(const VariableReader& aircraft) {
    return switchesOff(aircraft, {var::WingLight});
}

bool wheelWellLightsOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::WheelWellLight});
}

bool wheelWellLightsOff(const VariableReader& aircraft) {
    return switchesOff(aircraft, {var::WheelWellLight});
}

bool runwayTurnoffLightsOn(const VariableReader& aircraft) {
    return switchesOn(aircraft, {var::RunwayTurnoffLeft, var::RunwayTurnoffRight});
}

bool runwayTurnoffLightsOff(const VariableReader& aircraft) {
    return switchesOff(aircraft, {var::RunwayTurnoffLeft, var::RunwayTurnoffRight});
}

int autobrake(const VariableReader& aircraft) {
    return selector(aircraft, var::Autobrake);
}

int briefedLandingAutobrake(const VariableReader& aircraft) {
    const double setting = aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, briefed::Autobrake));
    if (std::isnan(setting) || setting < 1.0) {
        return b38m::autobrake::Two;
    }
    if (setting >= b38m::autobrake::BriefedMax) {
        return b38m::autobrake::Max;
    }
    return b38m::autobrake::Off + static_cast<int>(std::lround(setting));
}

}  // namespace state

}  // namespace vc::b38m
