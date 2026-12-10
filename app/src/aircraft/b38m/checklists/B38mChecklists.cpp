#include "B38mChecklists.h"

#include <cmath>
#include <map>
#include <string>

#include "aircraft/b38m/B38mControls.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/voice/SpeechWords.h"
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
using Alternatives = std::function<std::vector<std::string>(const VariableReader&)>;

/** Rounding of the fuel quantity read out, in kilograms */
constexpr double FUEL_ROUNDING_KG = 100.0;

ChecklistItem item(std::string name, PhraseId challenge, Responder responder, Response response,
                   domain::Condition verify = {}, Alternatives alternatives = {}) {
    return ChecklistItem{std::move(name), std::move(challenge), responder,
                         std::move(response), std::move(verify), std::move(alternatives)};
}

void append(std::vector<PhraseId>& target, const std::vector<PhraseId>& parts) {
    target.insert(target.end(), parts.begin(), parts.end());
}

/**
 * The language of the numbers the captain says (the voice language, see SPEECH_LANGUAGE_VARIABLE): the numbers are in
 * that language in every pack, the rest of a checklist response is English text
 */
std::string numberLanguage(const VariableReader& aircraft) {
    return aircraft.text(app::SPEECH_LANGUAGE_VARIABLE).value_or("en");
}

/** A number as the crew reads it, in words for the speech recognition: "one two thousand four hundred" */
std::string spokenNumber(double value, const std::string& language) {
    std::string text;
    for (const auto& phrase : phrases::number(value)) {
        text += (text.empty() ? "" : " ") + app::numberWord(language, phrase);
    }
    return text;
}

/** Digits one by one in words: "270" -> "two seven zero" */
std::string spokenDigits(const std::string& digits, const std::string& language) {
    std::string text;
    for (const auto& phrase : phrases::digits(digits)) {
        text += (text.empty() ? "" : " ") + app::numberWord(language, phrase);
    }
    return text;
}

/** The fuel quantity read out, empty if unknown */
std::string fuelQuantityWords(const VariableReader& aircraft) {
    const double kg = aircraft.read(var::FuelQuantity);
    if (std::isnan(kg) || kg <= 0.0) {
        return {};
    }
    return spokenNumber(std::round(kg / FUEL_ROUNDING_KG) * FUEL_ROUNDING_KG, numberLanguage(aircraft));
}

/** "Twelve thousand four hundred, pumps on" or just "pumps on": the unit is left out in the cockpit */
std::vector<std::string> fuelAlternatives(const VariableReader& aircraft) {
    const auto quantity = fuelQuantityWords(aircraft);
    if (quantity.empty()) {
        return {};
    }
    return {quantity + " pumps on", quantity + " " + app::kilosWord(numberLanguage(aircraft)), quantity, "pumps on"};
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

/** The heading read out as three digits ("270", "005", "360"), empty if unknown */
std::string headingDigits(const VariableReader& aircraft) {
    const double heading = aircraft.read(var::Heading);
    if (std::isnan(heading)) {
        return {};
    }
    const int value = static_cast<int>(std::lround(heading)) % 360;
    char text[4];
    std::snprintf(text, sizeof(text), "%03d", value == 0 ? 360 : value);
    return text;
}

/** "Heading two seven zero, altimeter one zero one three" */
std::vector<PhraseId> flightInstrumentsResponse(const VariableReader& aircraft) {
    std::vector<PhraseId> result{"heading"};
    append(result, phrases::digits(headingDigits(aircraft)));
    result.emplace_back("altimeter");
    const double qnh = aircraft.read(var::Qnh);
    if (!std::isnan(qnh) && qnh > 0.0) {
        append(result, phrases::digits(std::to_string(std::lround(qnh))));
    } else {
        result.emplace_back("respSet");
    }
    return result;
}

/** "Two seven zero" for the heading and "two seven zero, one zero one three": the labels are left out */
std::vector<std::string> flightInstrumentsAlternatives(const VariableReader& aircraft) {
    const auto heading = headingDigits(aircraft);
    if (heading.empty()) {
        return {};
    }
    const auto language = numberLanguage(aircraft);
    const auto words = spokenDigits(heading, language);
    std::vector<std::string> result{"heading " + words};
    const double qnh = aircraft.read(var::Qnh);
    if (!std::isnan(qnh) && qnh > 0.0) {
        const auto altimeter = spokenDigits(std::to_string(std::lround(qnh)), language);
        result.push_back(words + " altimeter " + altimeter);
        result.push_back(words + " " + altimeter);
    } else {
        result.push_back(words);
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

/** "Flaps thirty", "thirty green light": the value alone, or the light alone after it */
std::vector<std::string> flapsAlternatives(const VariableReader& aircraft) {
    const auto value = spokenNumber(flaps::degreesOf(state::flapsIndex(aircraft)), numberLanguage(aircraft));
    return {"flaps " + value, value + " green light", "flaps " + value + " green"};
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

/** "Vee ref one four two", "one four two minimums two hundred": the labels may be left out */
std::vector<std::string> landingDataAlternatives(const VariableReader& aircraft) {
    const double vref = aircraft.read(domain::briefingVariable(BriefingKind::Approach, "vref"));
    const double minimums = aircraft.read(domain::briefingVariable(BriefingKind::Approach, "minimums"));
    const bool hasVref = !std::isnan(vref) && vref > 0.0;
    const bool hasMinimums = !std::isnan(minimums) && minimums > 0.0;
    std::vector<std::string> result;
    const auto language = numberLanguage(aircraft);
    const auto vrefWords = hasVref ? spokenDigits(std::to_string(std::lround(vref)), language) : std::string();
    const auto minimumsWords = hasMinimums ? spokenNumber(minimums, language) : std::string();
    if (hasVref) {
        result.push_back("vee ref " + vrefWords);
    }
    if (hasVref && hasMinimums) {
        result.push_back(vrefWords + " minimums " + minimumsWords);
        result.push_back(vrefWords + " " + minimumsWords);
    } else if (hasMinimums) {
        result.push_back("minimums " + minimumsWords);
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
                 respond("respClosedAndLocked"), {}, domain::alsoSaid({"closed"})),
            item("Fuel ... ___ KGS, pumps ON", "clFuel", Responder::Captain, fuelResponse, {}, fuelAlternatives),
            item("Pressurization mode selector ... AUTO", "clPressurizationModeSelector", Responder::FirstOfficer,
                 respond("respAuto")),
            item("Flight instruments ... Heading ___, Altimeter ___", "clFlightInstruments", Responder::Both,
                 flightInstrumentsResponse, {}, flightInstrumentsAlternatives),
            item("Parking brake ... Set", "clParkingBrake", Responder::Captain, respond("respSet"),
                 [](const VariableReader& a) { return a.isOn(var::ParkingBrake); }),
            item("Fuel control switches ... CUTOFF", "clFuelControlSwitches", Responder::Captain,
                 respond("respCutoff"), state::enginesShutDown, domain::alsoSaid({"cut off"})),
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
                 respond("respIdleDetent"), state::bothEnginesRunning, domain::alsoSaid({"idle"})),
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
                 [](const VariableReader& a) { return flapsAt(a, state::briefedTakeoffFlaps(a)); }, flapsAlternatives),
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
            item("Landing data ... VREF ___, Minimums ___", "clLandingData", Responder::Both, landingDataResponse, {},
                 landingDataAlternatives),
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
            item("Altimeters ... ___", "clAltimeters", Responder::Both, altimetersResponse, {},
                 domain::alsoSaid({"set"})),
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
                 state::gearDown,
                 // "down, three green" is what is really said: the three green gear lights
                 domain::alsoSaid({"down three green", "gear down three green", "gear down", "three green"})),
            item("Flaps ... ___, green light", "clFlaps", Responder::PilotFlying, flapsResponse(true),
                 [](const VariableReader& a) { return state::flapsIndex(a) >= state::briefedLandingFlaps(a); },
                 flapsAlternatives),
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
                 state::enginesShutDown, domain::alsoSaid({"cut off"})),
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
