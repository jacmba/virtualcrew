// A32X normal checklists, Airbus wording. PROVISIONAL: the wording comes from the public research
// (docs/research/airbus-a320-sop.md), to be replaced by the Fenix EFB checklist; one file to change.
#include "A32xChecklists.h"

#include <cmath>

#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xVariables.h"
#include "application/voice/SpeechWords.h"
#include "domain/Phrases.h"

namespace vc::a32x {

using domain::ChecklistItem;
using domain::PhraseId;
using domain::Responder;
using domain::respond;
using domain::VariableReader;
namespace phrases = domain::phrases;

namespace {

using Response = std::function<std::vector<PhraseId>(const VariableReader&)>;

constexpr double FUEL_ROUNDING_KG = 100.0;

ChecklistItem item(std::string name, PhraseId challenge, Responder responder, Response response,
                   domain::Condition verify = {},
                   std::function<std::vector<std::string>(const VariableReader&)> alternatives = {}) {
    return ChecklistItem{std::move(name), std::move(challenge), responder,
                         std::move(response), std::move(verify), std::move(alternatives)};
}

/** A fixed response */
ChecklistItem fixed(std::string name, PhraseId challenge, Responder responder, PhraseId response,
                    domain::Condition verify = {}) {
    return item(std::move(name), std::move(challenge), responder, respond(std::move(response)), std::move(verify));
}

std::string numberLanguage(const VariableReader& aircraft) {
    return aircraft.text(app::SPEECH_LANGUAGE_VARIABLE).value_or("en");
}

std::string spokenNumber(double value, const std::string& language) {
    std::string text;
    for (const auto& phrase : phrases::number(value)) {
        text += (text.empty() ? "" : " ") + app::numberWord(language, phrase);
    }
    return text;
}

std::string spokenDigits(const std::string& digits, const std::string& language) {
    std::string text;
    for (const auto& phrase : phrases::digits(digits)) {
        text += (text.empty() ? "" : " ") + app::numberWord(language, phrase);
    }
    return text;
}

double fuelKg(const VariableReader& aircraft) {
    const double kg = aircraft.read(var::FuelQuantity);
    return std::isnan(kg) || kg <= 0.0 ? 0.0 : std::round(kg / FUEL_ROUNDING_KG) * FUEL_ROUNDING_KG;
}

/** "Twelve thousand four hundred kilograms" (just "set" when the quantity is unknown) */
std::vector<PhraseId> fuelResponse(const VariableReader& aircraft) {
    const double kg = fuelKg(aircraft);
    if (kg <= 0.0) {
        return {"respChecked"};
    }
    auto result = phrases::number(kg);
    result.emplace_back("kilograms");
    return result;
}

std::vector<std::string> fuelAlternatives(const VariableReader& aircraft) {
    const double kg = fuelKg(aircraft);
    if (kg <= 0.0) {
        return {};
    }
    const auto language = numberLanguage(aircraft);
    const auto quantity = spokenNumber(kg, language);
    return {quantity, quantity + " " + app::kilosWord(language)};
}

/** "One zero one three set": the barometric reference as the pilots read it */
std::vector<PhraseId> baroResponse(const VariableReader& aircraft) {
    const double qnh = aircraft.read(var::Qnh);
    if (std::isnan(qnh) || qnh <= 0.0) {
        return {"respSet"};
    }
    auto result = phrases::digits(std::to_string(std::lround(qnh)));
    result.emplace_back("respSet");
    return result;
}

std::vector<std::string> baroAlternatives(const VariableReader& aircraft) {
    const double qnh = aircraft.read(var::Qnh);
    if (std::isnan(qnh) || qnh <= 0.0) {
        return {};
    }
    return {spokenDigits(std::to_string(std::lround(qnh)), numberLanguage(aircraft))};
}

/** "Config one plus F", "config two", "config three" from the flaps lever */
std::vector<PhraseId> confResponse(const VariableReader& aircraft) {
    switch (state::flapsPosition(aircraft)) {
        case flaps::Two: return {"confTwo"};
        case flaps::Three: return {"confThree"};
        case flaps::Full: return {"confFull"};
        default: return {"confOnePlusF"};
    }
}

/** The autobrake selected, from its lamps */
std::vector<PhraseId> autobrakeResponse(const VariableReader& aircraft) {
    switch (state::autobrakeLevel(aircraft)) {
        case 1: return {"respLow"};
        case 2: return {"respMedium"};
        case 3: return {"respMax"};
        default: return {"respOff"};
    }
}

domain::Condition levelFlaps() {
    return [](const VariableReader& a) { return state::flapsPosition(a) > flaps::Up; };
}

}  // namespace

std::vector<domain::Checklist> normalChecklists() {
    std::vector<domain::Checklist> result;
    constexpr auto both = Responder::Both;
    constexpr auto pf = Responder::PilotFlying;
    constexpr auto pm = Responder::PilotMonitoring;

    result.push_back({checklist::BeforeStartAbove, "BEFORE START (down to the line)", "beforeStartDownToLine",
                      "beforeStartDownToLineComplete",
                      {
                          fixed("Cockpit preparation ... Completed", "clCockpitPrep", both, "respCompleted"),
                          fixed("Signs ... On", "clSigns", pf, "respOn", state::signsOn),
                          fixed("ADIRS ... Nav", "clAdirs", pf, "respNav", state::irsNav),
                          item("Fuel quantity ... __ kg", "clFuelQuantity", pf, fuelResponse, {}, fuelAlternatives),
                          fixed("Takeoff data ... Set", "clTakeoffData", pf, "respSet"),
                          item("Baro ref ... __ Set", "clBaroRef", both, baroResponse, {}, baroAlternatives),
                      }});

    result.push_back({checklist::BeforeStartBelow, "BEFORE START (below the line)", "beforeStartBelowLine",
                      "beforeStartChecklistComplete",
                      {
                          fixed("Windows and doors ... Closed", "clWindowsDoors", both, "respClosed"),
                          fixed("Beacon ... On", "clBeacon", pf, "respOn",
                                [](const VariableReader& a) { return state::switchedOn(a, var::Beacon); }),
                          fixed("Thrust levers ... Idle", "clThrustLevers", pf, "respIdle", state::thrustLeversIdle),
                          fixed("Parking brake ... As required", "clParkingBrake", pf, "respAsRequired"),
                      }});

    result.push_back({checklist::BeforeTakeoffAbove, "BEFORE TAKEOFF (down to the line)", "beforeTakeoffDownToLine",
                      "beforeTakeoffDownToLineComplete",
                      {
                          fixed("Flight controls ... Checked", "clFlightControls", both, "respChecked"),
                          fixed("Flight instruments ... Checked", "clFlightInstruments", both, "respChecked"),
                          fixed("Briefing ... Confirmed", "clBriefing", pf, "respConfirmed"),
                          item("Flap setting ... Config __", "clFlapSetting", both, confResponse, levelFlaps()),
                          fixed("Takeoff speeds and thrust ... Confirmed", "clTakeoffSpeeds", both, "respConfirmed"),
                          fixed("ATC ... Set", "clAtc", pf, "respSet"),
                          fixed("ECAM memo ... Takeoff no blue", "clEcamMemo", pf, "respTakeoffNoBlue"),
                      }});

    result.push_back({checklist::BeforeTakeoffBelow, "BEFORE TAKEOFF (below the line)", "beforeTakeoffBelowLine",
                      "beforeTakeoffChecklistComplete",
                      {
                          fixed("Cabin crew ... Advised", "clCabinCrew", pf, "respAdvised"),
                          fixed("Takeoff runway ... Confirmed", "clTakeoffRunway", both, "respConfirmed"),
                          fixed("Spoilers ... Armed", "clSpoilers", pf, "respArmed", state::groundSpoilersArmed),
                          fixed("T.O. config ... Normal", "clToConfig", pf, "respNormal",
                                [](const VariableReader& a) { return !state::masterLampLit(a); }),
                          fixed("TCAS ... TA/RA", "clTcas", pf, "respTaRa",
                                [](const VariableReader& a) { return state::tcasMode(a) >= tcas::TraOnly; }),
                          fixed("Engine mode selector ... As required", "clEngineMode", pf, "respAsRequired"),
                          fixed("Packs ... As required", "clPacks", pf, "respAsRequired"),
                      }});

    result.push_back({checklist::AfterTakeoff, "AFTER TAKEOFF", "afterTakeoffChecklist", "afterTakeoffChecklistComplete",
                      {
                          fixed("Landing gear ... Up", "clLandingGear", pm, "respUp",
                                [](const VariableReader& a) { return !state::gearDown(a); }),
                          fixed("Flaps ... Retracted", "clFlaps", pm, "respRetracted",
                                [](const VariableReader& a) { return state::flapsPosition(a) == flaps::Up; }),
                          fixed("Packs ... On", "clPacks", pm, "respOn"),
                      }});

    result.push_back({checklist::Approach, "APPROACH", "approachChecklist", "approachChecklistComplete",
                      {
                          fixed("Briefing ... Confirmed", "clBriefing", pf, "respConfirmed"),
                          fixed("ECAM status ... Checked", "clEcamStatus", pf, "respChecked"),
                          fixed("Seat belts ... On", "clSeatBelts", pf, "respOn", state::signsOn),
                          item("Baro ref ... __ Set", "clBaroRef", both, baroResponse, {}, baroAlternatives),
                          fixed("Minimum ... Set", "clMinimum", both, "respSet"),
                          fixed("Engine mode selector ... As required", "clEngineMode", pf, "respAsRequired"),
                      }});

    result.push_back({checklist::Landing, "LANDING", "landingChecklist", "landingChecklistComplete",
                      {
                          fixed("Cabin crew ... Advised", "clCabinCrew", pf, "respAdvised"),
                          item("A/THR ... Speed", "clAthr", pf, respond("respSpeed"), {},
                               [](const VariableReader&) { return std::vector<std::string>{"off", "speed or off"}; }),
                          item("Autobrake ... __", "clAutobrake", pf, autobrakeResponse),
                          fixed("ECAM memo ... Landing no blue", "clEcamMemo", pf, "respLandingNoBlue"),
                      }});

    result.push_back({checklist::Shutdown, "PARKING", "parkingChecklist", "parkingChecklistComplete",
                      {
                          fixed("APU bleed ... On", "clApuBleed", pf, "respOn"),
                          fixed("Engines ... Off", "clEngines", pf, "respOff", state::enginesShutDown),
                          fixed("Seat belts ... Off", "clSeatBelts", pf, "respOff",
                                [](const VariableReader& a) { return !state::signsOn(a); }),
                          fixed("Exterior lights ... As required", "clExtLights", pf, "respAsRequired"),
                          fixed("Fuel pumps ... Off", "clFuelPumps", pf, "respOff"),
                          fixed("Parking brake and chocks ... As required", "clParkBrakeChocks", pf, "respAsRequired"),
                      }});

    result.push_back({checklist::Secure, "SECURE", "secureChecklist", "secureChecklistComplete",
                      {
                          fixed("ADIRS ... Off", "clAdirs", pf, "respOff",
                                [](const VariableReader& a) {
                                    return !state::switchedOn(a, var::Irs1) && !state::switchedOn(a, var::Irs2) &&
                                           !state::switchedOn(a, var::Irs3);
                                }),
                          fixed("Oxygen ... Off", "clOxygen", pf, "respOff"),
                          fixed("APU bleed ... Off", "clApuBleed", pf, "respOff",
                                [](const VariableReader& a) { return !state::switchedOn(a, var::ApuBleed); }),
                          fixed("Emergency exit lights ... Off", "clEmergencyExitLights", pf, "respOff"),
                          fixed("Signs ... Off", "clSigns", pf, "respOff",
                                [](const VariableReader& a) { return !state::signsOn(a); }),
                          fixed("APU and batteries ... Off", "clApuBattery", pf, "respOff"),
                      }});

    return result;
}

}  // namespace vc::a32x
