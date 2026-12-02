#include "B38mChecklists.h"

#include <cmath>
#include <string>

#include "aircraft/b38m/B38mControls.h"
#include "aircraft/b38m/B38mVariables.h"
#include "domain/Crew.h"
#include "domain/Phrases.h"

namespace vc::b38m {

using domain::BriefingKind;
using domain::ChecklistItem;
using domain::PhraseId;
using domain::Responder;
using domain::VariableReader;
using domain::respond;
namespace phrases = domain::phrases;

namespace {

using Response = std::function<std::vector<PhraseId>(const VariableReader&)>;

/** Rounding of the fuel quantity read out, in kilograms */
constexpr double FUEL_ROUNDING_KG = 100.0;

ChecklistItem item(std::string name, PhraseId challenge, Responder responder, Response response,
                   domain::Condition verify = {}) {
    return ChecklistItem{std::move(name), std::move(challenge), responder, std::move(response), std::move(verify)};
}

void append(std::vector<PhraseId>& target, const std::vector<PhraseId>& parts) {
    target.insert(target.end(), parts.begin(), parts.end());
}

/** "Twelve thousand four hundred kilograms, pumps on" */
std::vector<PhraseId> fuelResponse(const VariableReader& aircraft) {
    const double kg = aircraft.read(var::FuelQuantity);
    std::vector<PhraseId> result;
    if (!std::isnan(kg) && kg > 0.0) {
        append(result, phrases::number(std::round(kg / FUEL_ROUNDING_KG) * FUEL_ROUNDING_KG));
        result.emplace_back("kilograms");
    }
    result.emplace_back("pumpsOn");
    return result;
}

/** "Heading two seven zero, altimeter one zero one three" */
std::vector<PhraseId> flightInstrumentsResponse(const VariableReader& aircraft) {
    std::vector<PhraseId> result{"heading"};
    const double heading = aircraft.read(var::Heading);
    if (!std::isnan(heading)) {
        const int value = static_cast<int>(std::lround(heading)) % 360;
        char text[4];
        std::snprintf(text, sizeof(text), "%03d", value == 0 ? 360 : value);
        append(result, phrases::digits(text));
    }
    result.emplace_back("altimeter");
    const double qnh = aircraft.read(var::Qnh);
    if (!std::isnan(qnh) && qnh > 0.0) {
        append(result, phrases::digits(std::to_string(std::lround(qnh))));
    } else {
        result.emplace_back("respSet");
    }
    return result;
}

/** "Flaps five, green light" */
Response flapsResponse(bool greenLight) {
    return [greenLight](const VariableReader& aircraft) {
        std::vector<PhraseId> result{"flaps"};
        append(result, phrases::number(flaps::degreesOf(state::flapsIndex(aircraft))));
        if (greenLight) {
            result.emplace_back("greenLight");
        }
        return result;
    };
}

/** The position of the engine start switches: CONT or OFF */
std::vector<PhraseId> engineStartSwitchesResponse(const VariableReader& aircraft) {
    return {state::engineStartSwitchesAt(aircraft, ignition::Continuous) ? "respContinuous" : "respOff"};
}

/** The autobrake as briefed: RTO for the takeoff, 1, 2, 3 or MAX for the landing */
std::vector<PhraseId> autobrakeResponse(const VariableReader& aircraft) {
    const double setting = aircraft.read(domain::briefingVariable(BriefingKind::Approach, briefed::Autobrake));
    if (std::isnan(setting)) {
        return {"respSet"};
    }
    if (setting >= 4.0) {
        return {"respMax"};
    }
    if (setting <= 0.0) {
        return {"respOff"};
    }
    return {phrases::digit(static_cast<int>(std::lround(setting)))};
}

/** "VREF one four two, minimums two hundred" */
std::vector<PhraseId> landingDataResponse(const VariableReader& aircraft) {
    const double vref = aircraft.read(domain::briefingVariable(BriefingKind::Approach, "vref"));
    const double minimums = aircraft.read(domain::briefingVariable(BriefingKind::Approach, "minimums"));
    std::vector<PhraseId> result;
    if (!std::isnan(vref) && vref > 0.0) {
        result.emplace_back("vref");
        append(result, phrases::digits(std::to_string(std::lround(vref))));
    }
    if (!std::isnan(minimums) && minimums > 0.0) {
        result.emplace_back("minimums");
        append(result, phrases::number(minimums));
    }
    if (result.empty()) {
        result.emplace_back("respSet");
    }
    return result;
}

/** "One zero one three" */
std::vector<PhraseId> altimetersResponse(const VariableReader& aircraft) {
    const double qnh = aircraft.read(var::Qnh);
    if (std::isnan(qnh) || qnh <= 0.0) {
        return {"respSet"};
    }
    return phrases::digits(std::to_string(std::lround(qnh)));
}

bool flapsAt(const VariableReader& aircraft, int index) {
    return state::flapsIndex(aircraft) == index;
}

}  // namespace

std::vector<domain::Checklist> normalChecklists() {
    std::vector<domain::Checklist> result;

    result.push_back({
        checklist::BeforeStart,
        "BEFORE START",
        "beforeStartChecklist",
        "beforeStartChecklistComplete",
        {
            item("Flight deck door ... Closed and locked", "clFlightDeckDoor", Responder::FirstOfficer,
                 respond("respClosedAndLocked")),
            item("Fuel ... ___ KGS, pumps ON", "clFuel", Responder::Captain, fuelResponse),
            item("Pressurization mode selector ... AUTO", "clPressurizationModeSelector", Responder::FirstOfficer,
                 respond("respAuto")),
            item("Flight instruments ... Heading ___, Altimeter ___", "clFlightInstruments", Responder::Both,
                 flightInstrumentsResponse),
            item("Parking brake ... Set", "clParkingBrake", Responder::Captain, respond("respSet"),
                 [](const VariableReader& a) { return a.isOn(var::ParkingBrake); }),
            item("Fuel control switches ... CUTOFF", "clFuelControlSwitches", Responder::Captain,
                 respond("respCutoff"), state::enginesShutDown),
        },
    });

    result.push_back({
        checklist::BeforeTaxi,
        "BEFORE TAXI",
        "beforeTaxiChecklist",
        "beforeTaxiChecklistComplete",
        {
            item("Generators ... On", "clGenerators", Responder::Captain, respond("respOn")),
            // TODO(b38m): not verified, the probe heat switches are not read correctly in the simulator yet
            item("Probe heat ... On", "clProbeHeat", Responder::Captain, respond("respOn")),
            item("Anti-ice ... ___", "clAntiIce", Responder::Captain,
                 [](const VariableReader& a) {
                     return std::vector<PhraseId>{state::antiIce(a) > antiIce::Off ? "respOn" : "respOff"};
                 }),
            item("Isolation valve ... AUTO", "clIsolationValve", Responder::Captain, respond("respAuto")),
            item("Engine start switches ... ___", "clEngineStartSwitches", Responder::Captain, engineStartSwitchesResponse),
            item("Recall ... Checked", "clRecall", Responder::Both, respond("respChecked")),
            item("Autobrake ... RTO", "clAutobrake", Responder::Captain, respond("respRto")),
            item("Engine start levers ... IDLE detent", "clEngineStartLevers", Responder::Captain,
                 respond("respIdleDetent"), state::bothEnginesRunning),
            item("Flight controls ... Checked", "clFlightControls", Responder::Captain, respond("respChecked"),
                 [](const VariableReader& a) { return a.isOn(FLIGHT_CONTROLS_CHECKED); }),
            item("Ground equipment ... Clear", "clGroundEquipment", Responder::Both, respond("respClear")),
        },
    });

    result.push_back({
        checklist::BeforeTakeoff,
        "BEFORE TAKEOFF",
        "beforeTakeoffChecklist",
        "beforeTakeoffChecklistComplete",
        {
            item("Flaps ... ___, green light", "clFlaps", Responder::PilotFlying, flapsResponse(true),
                 [](const VariableReader& a) { return flapsAt(a, state::briefedTakeoffFlaps(a)); }),
            item("Stabilizer trim ... ___ units", "clStabilizerTrim", Responder::PilotFlying, respond("respSet")),
        },
    });

    result.push_back({
        checklist::AfterTakeoff,
        "AFTER TAKEOFF",
        "afterTakeoffChecklist",
        "afterTakeoffChecklistComplete",
        {
            item("Engine bleeds ... On", "clEngineBleeds", Responder::PilotMonitoring, respond("respOn")),
            item("Packs ... AUTO", "clPacks", Responder::PilotMonitoring, respond("respAuto")),
            item("Landing gear ... UP and OFF", "clLandingGear", Responder::PilotMonitoring,
                 respond("respUpAndOff"), [](const VariableReader& a) { return !state::gearDown(a); }),
            item("Flaps ... UP, no lights", "clFlaps", Responder::PilotMonitoring, respond("respUpNoLights"),
                 [](const VariableReader& a) { return flapsAt(a, flaps::Up); }),
        },
    });

    result.push_back({
        checklist::Descent,
        "DESCENT",
        "descentChecklist",
        "descentChecklistComplete",
        {
            item("Pressurization ... LAND ALT ___", "clPressurization", Responder::PilotMonitoring,
                 respond("respSet")),
            item("Recall ... Checked", "clRecall", Responder::Both, respond("respChecked")),
            item("Autobrake ... ___", "clAutobrake", Responder::PilotMonitoring, autobrakeResponse),
            item("Landing data ... VREF ___, Minimums ___", "clLandingData", Responder::Both, landingDataResponse),
            item("Approach briefing ... Completed", "clApproachBriefing", Responder::PilotFlying,
                 respond("respCompleted")),
        },
    });

    result.push_back({
        checklist::Approach,
        "APPROACH",
        "approachChecklist",
        "approachChecklistComplete",
        {
            item("Altimeters ... ___", "clAltimeters", Responder::Both, altimetersResponse),
        },
    });

    result.push_back({
        checklist::Landing,
        "LANDING",
        "landingChecklist",
        "landingChecklistComplete",
        {
            item("Engine start switches ... ___", "clEngineStartSwitches", Responder::PilotFlying,
                 engineStartSwitchesResponse),
            item("Speedbrake ... ARMED", "clSpeedbrake", Responder::PilotFlying, respond("respArmed"),
                 [](const VariableReader& a) { return a.isOn(var::SpeedbrakeArmed); }),
            item("Landing gear ... Down", "clLandingGear", Responder::PilotFlying, respond("respDown"),
                 state::gearDown),
            item("Flaps ... ___, green light", "clFlaps", Responder::PilotFlying, flapsResponse(true),
                 [](const VariableReader& a) { return state::flapsIndex(a) >= state::briefedLandingFlaps(a); }),
        },
    });

    result.push_back({
        checklist::Shutdown,
        "SHUTDOWN",
        "shutdownChecklist",
        "shutdownChecklistComplete",
        {
            item("Fuel pumps ... Off", "clFuelPumps", Responder::Captain, respond("respOff")),
            // TODO(b38m): not verified, see the before taxi checklist
            item("Probe heat ... Off", "clProbeHeat", Responder::Captain, respond("respOff")),
            item("Hydraulic panel ... Set", "clHydraulicPanel", Responder::Captain, respond("respSet")),
            item("Flaps ... UP", "clFlaps", Responder::PilotFlying, respond("respUp"),
                 [](const VariableReader& a) { return flapsAt(a, flaps::Up); }),
            item("Parking brake ... ___", "clParkingBrake", Responder::Captain,
                 [](const VariableReader& a) {
                     return std::vector<PhraseId>{a.isOn(var::ParkingBrake) ? "respSet" : "respReleased"};
                 }),
            item("Engine start levers ... CUTOFF", "clEngineStartLevers", Responder::Captain, respond("respCutoff"),
                 state::enginesShutDown),
            item("Weather radar ... Off", "clWeatherRadar", Responder::Both, respond("respOff")),
        },
    });

    result.push_back({
        checklist::Secure,
        "SECURE",
        "secureChecklist",
        "secureChecklistComplete",
        {
            item("IRSs ... OFF", "clIrs", Responder::Captain, respond("respOff")),
            item("Emergency exit lights ... OFF", "clEmergencyExitLights", Responder::Captain, respond("respOff")),
            item("Window heat ... Off", "clWindowHeat", Responder::Captain, respond("respOff")),
            item("Packs ... OFF", "clPacks", Responder::Captain, respond("respOff")),
        },
    });

    return result;
}

}  // namespace vc::b38m
