#include "A32xControls.h"

#include <algorithm>
#include <cmath>

#include "A32xVariables.h"
#include "domain/Crew.h"

namespace vc::a32x {

using domain::CockpitAction;
using domain::Gestures;
using domain::oneGesture;
using domain::VariableReader;

namespace {

/** Thrust lever input from which the thrust is FLX/MCT or TOGA */
constexpr double FLEX_THRUST_INPUT = 3.5;
/** Thrust lever input from which the thrust is TOGA (the FLX/MCT detent is 4, TOGA 5) */
constexpr double TOGA_THRUST_INPUT = 4.5;
/** N2 of a running engine, in percent */
constexpr double RUNNING_N2 = 50.0;
/** N2 of a stable engine (idle is about 60 percent, the start valve closes at 50 to 56), in percent */
constexpr double STABLE_N2 = 56.0;
/** Thrust lever input of the IDLE detent (1 REV, 2 IDLE, 3 CL, 4 FLX/MCT, 5 TOGA) */
constexpr double IDLE_INPUT = 2.0;
constexpr double LEVER_TOLERANCE = 0.1;
constexpr double REVERSER_DEPLOYED = 50.0;
constexpr double SPOILERS_DEPLOYED = 50.0;
constexpr double SPEEDBRAKE_DEPLOYED = 1.5;
/** Wing tanks in gallons -> kilograms, only to compare the imbalance with the tolerance of the SOP (jet fuel, 3.03 kg/gal) */
constexpr double KG_PER_GALLON = 3.03;
/** Transition altitude when the departure briefing has none, in feet (the cruise fallback altitude of the SOP) */
constexpr double DEFAULT_TRANSITION_ALTITUDE = 18000.0;
/** Gear position of a gear down and locked */
constexpr double GEAR_DOWN_POSITION = 0.99;

Gestures separately(std::initializer_list<Gestures> list) {
    Gestures result;
    for (const auto& gestures : list) {
        result.insert(result.end(), gestures.begin(), gestures.end());
    }
    return result;
}

}  // namespace

namespace controls {

Gestures set(std::string_view variable, int position) {
    return oneGesture({CockpitAction::setVariable(std::string(variable), position)});
}

Gestures press(std::string_view variable) {
    return oneGesture({CockpitAction::stepVariable(std::string(variable), 1.0)});
}

Gestures click(std::string_view variable) {
    return oneGesture({CockpitAction::stepVariable(std::string(variable), 1.0),
                       CockpitAction::stepVariable(std::string(variable), 1.0)});
}

Gestures click(std::string_view variable, const VariableReader& aircraft) {
    const double counter = aircraft.read(variable);
    const bool inProgress = !std::isnan(counter) && std::lround(counter) % 2 != 0;
    return inProgress ? press(variable) : click(variable);
}

Gestures gearUp() {
    return set(var::GearLever, 0);
}

Gestures gearDown() {
    return set(var::GearLever, 1);
}

Gestures flaps(int position) {
    return set(var::Flaps, position);
}

Gestures speedbrakeArm(bool armed) {
    return set(var::Speedbrake, armed ? 0 : 1);
}

Gestures speedbrakeRetract() {
    return set(var::Speedbrake, 1);
}

Gestures beacon(bool on) {
    return set(var::Beacon, on ? position::On : position::Off);
}

Gestures strobe(int value) {
    return set(var::Strobe, value);
}

Gestures wingLights(bool on) {
    return set(var::WingLights, on ? position::On : position::Off);
}

Gestures runwayTurnoff(bool on) {
    return set(var::RunwayTurnoff, on ? position::On : position::Off);
}

Gestures landingLights(bool on) {
    return separately({set(var::LandingLeft, on ? position::LandingOn : position::LandingOff),
                       set(var::LandingRight, on ? position::LandingOn : position::LandingOff)});
}

Gestures landingLightsRetract() {
    return separately({set(var::LandingLeft, position::LandingRetract), set(var::LandingRight, position::LandingRetract)});
}

Gestures noseLight(int value) {
    return set(var::NoseLight, value);
}

Gestures signs(bool on) {
    return set(var::Signs, on ? position::On : position::Off);
}

Gestures cabinChime() {
    // The chime to the cabin crew: a click of the CALLS ALL pushbutton (press + release, the counter + 2)
    return click(var::CallsAll);
}

Gestures noSmokingAuto() {
    return set(var::SignsSmoking, position::SmokingAuto);
}

Gestures noSmokingOff() {
    return set(var::SignsSmoking, position::SmokingOff);
}

Gestures irsNav() {
    return separately({set(var::Irs1, position::IrsNav), set(var::Irs2, position::IrsNav),
                       set(var::Irs3, position::IrsNav)});
}

Gestures irsOff() {
    return separately({set(var::Irs1, position::Off), set(var::Irs2, position::Off), set(var::Irs3, position::Off)});
}

Gestures batteries(bool on) {
    return separately({set(var::Battery1, on ? position::On : position::Off),
                       set(var::Battery2, on ? position::On : position::Off)});
}

Gestures engineModeNormal() {
    return set(var::EngineMode, position::EngineModeNormal);
}

Gestures apuStartClick() {
    auto start = click(var::ApuStart);
    start.front().pauseBeforeMs = APU_START_WAIT_MS;
    return start;
}

Gestures apuMasterAndStart() {
    auto gestures = apuMaster(true);
    for (auto& gesture : apuStartClick()) {
        gestures.push_back(std::move(gesture));
    }
    return gestures;
}

Gestures apuMaster(bool on) {
    return set(var::ApuMaster, on ? position::On : position::Off);
}

Gestures efisButtonsOff(const VariableReader& aircraft, std::span<const var::EfisButton> buttons) {
    Gestures gestures;
    for (const auto& entry : buttons) {
        if (state::switchedOn(aircraft, entry.lamp)) {
            const auto clicked = click(entry.button, aircraft);
            gestures.insert(gestures.end(), clicked.begin(), clicked.end());
        }
    }
    return gestures;
}

Gestures efisButtonsOn(const VariableReader& aircraft, std::span<const var::EfisButton> buttons) {
    Gestures gestures;
    for (const auto& entry : buttons) {
        if (state::switchedOff(aircraft, entry.lamp)) {
            const auto clicked = click(entry.button, aircraft);
            gestures.insert(gestures.end(), clicked.begin(), clicked.end());
        }
    }
    return gestures;
}

Gestures efisNavSelectorsOff(const VariableReader& aircraft) {
    Gestures gestures;
    for (const auto selector : var::EfisNavSelectors) {
        const double current = aircraft.read(selector);
        if (!std::isnan(current) && std::lround(current) != position::EfisNavOff) {
            const auto selected = set(selector, position::EfisNavOff);
            gestures.insert(gestures.end(), selected.begin(), selected.end());
        }
    }
    return gestures;
}

Gestures extPwrPress() {
    return press(var::ExtPwr);
}

Gestures apuBleed(bool on) {
    return set(var::ApuBleed, on ? position::On : position::Off);
}

Gestures engineAntiIce(bool on) {
    return separately({set(var::Engine1AntiIce, on ? position::On : position::Off),
                       set(var::Engine2AntiIce, on ? position::On : position::Off)});  // unverified
}

Gestures wingAntiIce(bool on) {
    return set(var::WingAntiIce, on ? position::On : position::Off);  // unverified
}

Gestures tcasMode(int mode) {
    return set(var::TcasMode, mode);
}

Gestures predictiveWindshear(bool on) {
    return set(var::PredictiveWindshear, on ? position::On : position::Off);
}

Gestures fuelPumpsOff() {
    Gestures gestures;
    for (const auto pump : var::FuelPumps) {
        const auto one = set(pump, position::Off);  // unverified
        gestures.insert(gestures.end(), one.begin(), one.end());
    }
    return gestures;
}

Gestures yellowElecPump(bool on) {
    return set(var::YellowElecPump, on ? position::On : position::Off);
}

Gestures packs(bool on) {
    return separately({set(var::Pack1, on ? position::On : position::Off),
                       set(var::Pack2, on ? position::On : position::Off)});  // unverified
}

Gestures autobrake(int level) {
    return click(var::Autobrake[level < 0 ? 0 : (level > 2 ? 2 : level)]);
}

Gestures autobrake(int level, const VariableReader& aircraft) {
    return click(var::Autobrake[level < 0 ? 0 : (level > 2 ? 2 : level)], aircraft);
}

Gestures terrainOnNd(const VariableReader& aircraft) {
    return click(var::TerrainOnNdFo, aircraft);
}

Gestures xpdrOperation(int position) {
    return set(var::XpdrOperation, position);
}

Gestures xpdrAltReporting(bool on) {
    return set(var::XpdrAltReporting, on ? position::On : position::Off);
}

Gestures weatherRadarSys(int position) {
    return set(var::WeatherRadarSys, position);
}

Gestures weatherRadarPredictiveWindshear(bool on) {
    return predictiveWindshear(on);
}

Gestures weatherRadarMultiscan(bool automatic) {
    return set(var::WeatherRadarMultiscan, automatic ? position::On : position::Off);
}

Gestures weatherRadarGcsAuto() {
    return set(var::WeatherRadarGcs, position::On);
}

Gestures baroStandard(bool firstOfficer) {
    return oneGesture({CockpitAction::stepVariable(std::string(firstOfficer ? var::Efis2BaroStd : var::Efis1BaroStd), 1.0)});
}

Gestures baroQnh(bool firstOfficer) {
    return oneGesture({CockpitAction::stepVariable(std::string(firstOfficer ? var::Efis2BaroStd : var::Efis1BaroStd), -1.0)});
}

Gestures takeoffConfigTest() {
    return click(var::EcamTo);
}

}  // namespace controls

namespace state {

double value(const VariableReader& aircraft, std::string_view name) {
    const double read = aircraft.read(name);
    return std::isnan(read) ? 0.0 : read;
}

bool fenixReady(const VariableReader& aircraft) {
    const double type = aircraft.read(var::AircraftType);
    return !std::isnan(type) && type >= 1.0 && type <= 4.0;
}

bool onGround(const VariableReader& aircraft) {
    return aircraft.isOn(var::OnGround);
}

bool airborne(const VariableReader& aircraft) {
    return !aircraft.isOn(var::OnGround);
}

double ias(const VariableReader& aircraft) {
    return value(aircraft, var::IndicatedAirspeed);
}

double groundSpeed(const VariableReader& aircraft) {
    return value(aircraft, var::GroundSpeed);
}

int flapsPosition(const VariableReader& aircraft) {
    return static_cast<int>(std::lround(value(aircraft, var::Flaps)));
}

bool gearDown(const VariableReader& aircraft) {
    return value(aircraft, var::GearPosition) >= GEAR_DOWN_POSITION;
}

bool parkingBrakeSet(const VariableReader& aircraft) {
    return aircraft.isOn(var::ParkingBrake);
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
    return (aircraft.isOn(var::EngineMaster1) && !engineRunning(aircraft, 1)) ||
           (aircraft.isOn(var::EngineMaster2) && !engineRunning(aircraft, 2));
}

namespace {

/**
 * A pedal reading as a fraction: the stock simvar is 0..1, a Fenix input could be a percentage (0..100), an axis of
 * 0..16383 (the positive half of the SimConnect axis) or 0..32767. UNVERIFIED scales: the larger reading wins
 */
std::optional<double> pedal(const VariableReader& aircraft, std::initializer_list<std::string_view> names) {
    std::optional<double> result;
    for (const auto name : names) {
        double read = aircraft.read(name);
        if (std::isnan(read)) {
            continue;
        }
        if (read > 100.0) {
            read /= read <= 16384.0 ? 16383.0 : 32767.0;
        } else if (read > 1.5) {
            read /= 100.0;
        }
        result = std::max(result.value_or(0.0), read);
    }
    return result;
}

}  // namespace

std::optional<double> brakeLeft(const VariableReader& aircraft) {
    return pedal(aircraft, {var::BrakeLeft, var::BrakeLeftEx1, var::FenixBrakeLeft});
}

std::optional<double> brakeRight(const VariableReader& aircraft) {
    return pedal(aircraft, {var::BrakeRight, var::BrakeRightEx1, var::FenixBrakeRight});
}

bool apuAvailable(const VariableReader& aircraft) {
    const double lamp = aircraft.read(var::ApuAvail);
    return std::isnan(lamp) ? switchedOn(aircraft, var::ApuMaster) : lamp > 0.5;
}

bool engineAntiIceOn(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::Engine1AntiIce) && switchedOn(aircraft, var::Engine2AntiIce);
}

bool wingAntiIceOn(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::WingAntiIce);
}

std::optional<bool> fuelBalanced(const VariableReader& aircraft) {
    const double left = aircraft.read(var::FuelLeftMain);
    const double right = aircraft.read(var::FuelRightMain);
    if (std::isnan(left) || std::isnan(right)) {
        return std::nullopt;
    }
    const double total = aircraft.read(var::FuelQuantity);
    // maximum tolerated discrepancy: 400 kg up to 6000 kg on board, 500 kg up to 12000 kg, 600 kg above
    const double tolerance = total <= 6000.0 ? 400.0 : (total < 12000.0 ? 500.0 : 600.0);
    return std::abs(left - right) * KG_PER_GALLON <= tolerance;
}

bool weatherRadarOn(const VariableReader& aircraft) {
    const int sys = weatherRadarSys(aircraft);
    return sys >= 0 && sys != position::RadarOff;
}

bool predictiveWindshearOn(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::PredictiveWindshear);
}

bool fuelPumpsOff(const VariableReader& aircraft) {
    for (const auto pump : var::FuelPumps) {
        if (switchedOn(aircraft, pump)) {
            return false;
        }
    }
    return true;
}

bool takeoffThrust(const VariableReader& aircraft) {
    return value(aircraft, var::ThrottleLeft) >= FLEX_THRUST_INPUT &&
           value(aircraft, var::ThrottleRight) >= FLEX_THRUST_INPUT;
}

bool takeoffThrustToga(const VariableReader& aircraft) {
    return value(aircraft, var::ThrottleLeft) >= TOGA_THRUST_INPUT &&
           value(aircraft, var::ThrottleRight) >= TOGA_THRUST_INPUT;
}

bool thrustLeversReverse(const VariableReader& aircraft) {
    return value(aircraft, var::ThrottleLeft) < IDLE_INPUT - LEVER_TOLERANCE &&
           value(aircraft, var::ThrottleRight) < IDLE_INPUT - LEVER_TOLERANCE;
}

bool thrustLeversIdle(const VariableReader& aircraft) {
    return value(aircraft, var::ThrottleLeft) <= IDLE_INPUT + LEVER_TOLERANCE &&
           value(aircraft, var::ThrottleRight) <= IDLE_INPUT + LEVER_TOLERANCE;
}

bool reversersDeployed(const VariableReader& aircraft) {
    return value(aircraft, var::Reverser1) >= REVERSER_DEPLOYED && value(aircraft, var::Reverser2) >= REVERSER_DEPLOYED;
}

bool spoilersDeployed(const VariableReader& aircraft) {
    return value(aircraft, var::SpoilersLeft) >= SPOILERS_DEPLOYED ||
           value(aircraft, var::Speedbrake) > SPEEDBRAKE_DEPLOYED;
}

bool groundSpoilersArmed(const VariableReader& aircraft) {
    const double handle = aircraft.read(var::Speedbrake);
    return !std::isnan(handle) && handle < 0.5;
}

bool enginesStable(const VariableReader& aircraft) {
    return aircraft.isOn(var::Engine1Combustion) && aircraft.isOn(var::Engine2Combustion) &&
           value(aircraft, var::Engine1N2) >= STABLE_N2 && value(aircraft, var::Engine2N2) >= STABLE_N2;
}

bool switchedOn(const VariableReader& aircraft, std::string_view name) {
    const double read = aircraft.read(name);
    return !std::isnan(read) && read > 0.5;
}

bool switchedOff(const VariableReader& aircraft, std::string_view name) {
    const double read = aircraft.read(name);
    return !std::isnan(read) && read <= 0.5;
}

bool anyEfisButtonOff(const VariableReader& aircraft, std::span<const var::EfisButton> buttons) {
    return std::any_of(buttons.begin(), buttons.end(),
                       [&aircraft](const var::EfisButton& entry) { return switchedOff(aircraft, entry.lamp); });
}

bool anyEfisButtonOn(const VariableReader& aircraft, std::span<const var::EfisButton> buttons) {
    return std::any_of(buttons.begin(), buttons.end(),
                       [&aircraft](const var::EfisButton& entry) { return switchedOn(aircraft, entry.lamp); });
}

bool efisNavSelectorOn(const VariableReader& aircraft) {
    return std::any_of(std::begin(var::EfisNavSelectors), std::end(var::EfisNavSelectors), [&aircraft](std::string_view selector) {
        const double current = aircraft.read(selector);
        return !std::isnan(current) && std::lround(current) != position::EfisNavOff;
    });
}

bool signsOn(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::Signs);
}

bool noSmokingAuto(const VariableReader& aircraft) {
    const double read = aircraft.read(var::SignsSmoking);
    return !std::isnan(read) && std::lround(read) == position::SmokingAuto;
}

bool noSmokingOff(const VariableReader& aircraft) {
    const double read = aircraft.read(var::SignsSmoking);
    return !std::isnan(read) && std::lround(read) == position::SmokingOff;
}

bool extPwrAvailable(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::ExtPwrAvail) && !switchedOn(aircraft, var::ExtPwrOn);
}

bool irsNav(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::Irs1) && switchedOn(aircraft, var::Irs2) && switchedOn(aircraft, var::Irs3);
}

bool engineModeNormal(const VariableReader& aircraft) {
    return std::lround(value(aircraft, var::EngineMode)) == position::EngineModeNormal;
}

int tcasMode(const VariableReader& aircraft) {
    const double read = aircraft.read(var::TcasMode);
    return std::isnan(read) ? -1 : static_cast<int>(std::lround(read));
}

int autobrakeLevel(const VariableReader& aircraft) {
    for (int level = 3; level >= 1; --level) {
        if (switchedOn(aircraft, var::AutobrakeLamp[level - 1])) {
            return level;
        }
    }
    return 0;
}

bool terrainOnNdLit(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::TerrainOnNdFoLamp);
}

int xpdrOperation(const VariableReader& aircraft) {
    const double read = aircraft.read(var::XpdrOperation);
    return std::isnan(read) ? -1 : static_cast<int>(std::lround(read));
}

bool xpdrAltReportingOn(const VariableReader& aircraft) {
    return switchedOn(aircraft, var::XpdrAltReporting);
}

int weatherRadarSys(const VariableReader& aircraft) {
    const double read = aircraft.read(var::WeatherRadarSys);
    return std::isnan(read) ? -1 : static_cast<int>(std::lround(read));
}

bool night(const VariableReader& aircraft) {
    const double time = aircraft.read(var::TimeOfDay);
    return time == 2.0 || time == 3.0;
}

std::optional<bool> baroInQnh(const VariableReader& aircraft, bool firstOfficer) {
    double lamp = aircraft.read(firstOfficer ? var::Efis2Qnh : var::Efis1Qnh);
    if (std::isnan(lamp) && firstOfficer) {
        lamp = aircraft.read(var::Efis1Qnh);
    }
    if (std::isnan(lamp)) {
        return std::nullopt;
    }
    return lamp > 0.5;
}

std::optional<BaroReadout> baroReadout(const VariableReader& aircraft, bool firstOfficer) {
    // inHg only when the captain's unit says so (the unit selector is common to both EFIS)
    const double unit = aircraft.read(var::Efis1BaroMode);
    if (!std::isnan(unit) && unit < 0.5) {
        const double inches = aircraft.read(var::Efis1BaroInch);
        if (std::isnan(inches) || inches < 20.0 || inches > 35.0) {
            return std::nullopt;
        }
        return BaroReadout{true, std::to_string(std::lround(inches * 100.0))};
    }
    double hpa = aircraft.read(firstOfficer ? var::Efis2BaroHpa : var::Efis1BaroHpa);
    if (std::isnan(hpa) || hpa < 500.0) {
        hpa = aircraft.read(firstOfficer ? var::Efis1BaroHpa : var::Efis2BaroHpa);
    }
    if (std::isnan(hpa) || hpa < 500.0 || hpa > 1200.0) {
        return std::nullopt;
    }
    return BaroReadout{false, std::to_string(std::lround(hpa))};
}

double transitionAltitude(const VariableReader& aircraft) {
    const double read = aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::TransitionAltitude));
    return !std::isnan(read) && read >= 1000.0 ? read : DEFAULT_TRANSITION_ALTITUDE;
}

double transitionLevelFeet(const VariableReader& aircraft) {
    const double read = aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, briefed::TransitionLevel));
    if (!std::isnan(read) && read >= 10.0) {
        return read * 100.0;
    }
    // not briefed: the first thousand feet above the transition altitude (6000 ft is FL070, 13000 ft is FL140); the level
    // of the default altitude (18000 ft, nothing briefed) is FL180
    const double altitude = aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::TransitionAltitude));
    if (std::isnan(altitude) || altitude < 1000.0) {
        return DEFAULT_TRANSITION_ALTITUDE;
    }
    return (std::floor(altitude / 1000.0) + 1.0) * 1000.0;
}

namespace {

/** A takeoff speed: briefed first, then the aircraft's variable */
std::optional<double> takeoffSpeed(const VariableReader& aircraft, const char* briefedField, std::string_view variable) {
    const double briefedValue =
        aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefedField));
    if (!std::isnan(briefedValue) && briefedValue > 0.0) {
        return briefedValue;
    }
    const double read = aircraft.read(variable);
    return std::isnan(read) || read <= 0.0 ? std::nullopt : std::optional(read);
}

}  // namespace

std::optional<double> v1(const VariableReader& aircraft) {
    return takeoffSpeed(aircraft, briefed::V1, var::PerfV1);
}

std::optional<double> vr(const VariableReader& aircraft) {
    return takeoffSpeed(aircraft, briefed::Vr, var::PerfVr);
}

std::optional<double> v2(const VariableReader& aircraft) {
    return takeoffSpeed(aircraft, briefed::V2, var::PerfV2);
}

std::optional<int> briefedTakeoffConf(const VariableReader& aircraft) {
    const double read = aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::TakeoffConf));
    const int conf = std::isnan(read) ? 0 : static_cast<int>(std::lround(read));
    return conf >= flaps::One && conf <= flaps::Three ? std::optional(conf) : std::nullopt;
}

int briefedLandingConf(const VariableReader& aircraft) {
    const double read = aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, briefed::LandingConf));
    const int conf = std::isnan(read) ? 0 : static_cast<int>(std::lround(read));
    return conf == flaps::Three ? flaps::Three : flaps::Full;
}

int briefedAutobrake(const VariableReader& aircraft) {
    const double read = aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, briefed::Autobrake));
    const int level = std::isnan(read) ? 0 : static_cast<int>(std::lround(read));
    return level >= 1 && level <= 3 ? level : 0;
}

std::optional<double> briefedMinimums(const VariableReader& aircraft) {
    const double read = aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, "minimums"));
    return std::isnan(read) || read <= 0.0 ? std::nullopt : std::optional(read);
}

bool briefedPacksOff(const VariableReader& aircraft) {
    return aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::PacksOff)) > 0.5;
}

int briefedAntiIce(const VariableReader& aircraft) {
    const double value = aircraft.read(domain::briefingVariable(domain::BriefingKind::Takeoff, briefed::AntiIce));
    return std::isnan(value) ? antiIce::Off
                             : std::clamp(static_cast<int>(std::lround(value)), antiIce::Off, antiIce::EngineAndWing);
}

bool lastFlight(const VariableReader& aircraft) {
    return aircraft.read(domain::briefingVariable(domain::BriefingKind::Approach, briefed::LastFlight)) > 0.5;
}

bool ssrPolicyIvao(const VariableReader& aircraft) {
    return aircraft.read(var::SsrPolicy) == 1.0;
}

bool masterLampLit(const VariableReader& aircraft) {
    for (const auto lamp : {var::MasterWarningCapt, var::MasterCautionCapt, var::MasterWarningFo,
                            var::MasterCautionFo}) {
        if (aircraft.isSet(lamp)) {
            return true;
        }
    }
    return false;
}

}  // namespace state

}  // namespace vc::a32x
