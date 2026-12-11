// A32X normal checklists, Airbus wording of the new SOP (Iberia Virtual A320 Family Operations Manual, vEZY normal checklist):
// COCKPIT PREPARATION, BEFORE START, AFTER START, TAXI, LINE-UP, APPROACH, LANDING, AFTER LANDING, PARKING, SECURING THE
// AIRCRAFT. The pilot monitoring reads the challenges. The response of the pilot flying states the actual configuration
// read from the aircraft (never "as required"); what the aircraft cannot tell is a fixed response.
#include "A32xChecklists.h"

#include <cmath>

#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xVariables.h"
#include "application/crew/CrewVariables.h"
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
using Alternatives = std::function<std::vector<std::string>(const VariableReader&)>;

constexpr double FUEL_ROUNDING_KG = 100.0;

ChecklistItem item(std::string name, PhraseId challenge, Responder responder, Response response,
                   domain::Condition verify = {}, Alternatives alternatives = {}) {
    return ChecklistItem{std::move(name), std::move(challenge), responder,
                         std::move(response), std::move(verify), std::move(alternatives)};
}

/** A fixed response */
ChecklistItem fixed(std::string name, PhraseId challenge, Responder responder, PhraseId response,
                    domain::Condition verify = {}, Alternatives alternatives = {}) {
    return item(std::move(name), std::move(challenge), responder, respond(std::move(response)), std::move(verify),
                std::move(alternatives));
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

/** "Twelve thousand four hundred kilograms, balanced" (just "checked" when the quantity is unknown) */
std::vector<PhraseId> fuelResponse(const VariableReader& aircraft) {
    const double kg = fuelKg(aircraft);
    if (kg <= 0.0) {
        return {"respChecked"};
    }
    auto result = phrases::number(kg);
    result.emplace_back("kilograms");
    // "balanced" only when the wing tanks are readable and agree within the tolerance of the SOP
    if (state::fuelBalanced(aircraft).value_or(false)) {
        result.emplace_back("respBalanced");
    }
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

/** "QNH one zero one three": the barometric reference as the pilots read it */
std::vector<PhraseId> baroResponse(const VariableReader& aircraft) {
    const double qnh = aircraft.read(var::Qnh);
    if (std::isnan(qnh) || qnh <= 0.0) {
        return {"respSet"};
    }
    std::vector<PhraseId> result = {"respQnh"};
    for (auto& digit : phrases::digits(std::to_string(std::lround(qnh)))) {
        result.push_back(std::move(digit));
    }
    return result;
}

std::vector<std::string> baroAlternatives(const VariableReader& aircraft) {
    const double qnh = aircraft.read(var::Qnh);
    if (std::isnan(qnh) || qnh <= 0.0) {
        return {};
    }
    const auto digits = spokenDigits(std::to_string(std::lround(qnh)), numberLanguage(aircraft));
    return {digits, "qnh " + digits};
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

/** The autobrake selected, from its lamps; not armed yet (it is at the gear down): the briefed one */
std::vector<PhraseId> autobrakeResponse(const VariableReader& aircraft) {
    int level = state::autobrakeLevel(aircraft);
    if (level == 0) {
        level = state::briefedAutobrake(aircraft);
    }
    switch (level) {
        case 1: return {"respLow"};
        case 2: return {"respMedium"};
        case 3: return {"respMax"};
        default: return {"respOff"};
    }
}

/** The parking brake as it is set: "on" or "off" */
std::vector<PhraseId> parkingBrakeResponse(const VariableReader& aircraft) {
    return {state::parkingBrakeSet(aircraft) ? "respOn" : "respOff"};
}

/** The anti ice: off, "engines on", "engines on, wings on" */
std::vector<PhraseId> antiIceResponse(const VariableReader& aircraft) {
    const bool engines = state::engineAntiIceOn(aircraft);
    const bool wing = state::wingAntiIceOn(aircraft);
    if (engines && wing) {
        return {"respEnginesAndWingsOn"};
    }
    if (engines) {
        return {"respEnginesOn"};
    }
    return {wing ? "respSet" : "respOff"};
}

/** The pitch trim set at the CG of the load sheet: "twenty six point one percent" */
std::vector<PhraseId> pitchTrimResponse(const VariableReader& aircraft) {
    const double cg = aircraft.read(app::crew::var::CgPercent);
    if (std::isnan(cg) || cg <= 0.0 || cg >= 100.0) {
        return {"respSet"};
    }
    const long tenths = std::lround(cg * 10.0);
    auto result = phrases::number(static_cast<double>(tenths / 10));
    result.emplace_back("afPoint");
    result.push_back(phrases::digit(static_cast<int>(tenths % 10)));
    result.emplace_back("unitPercent");
    return result;
}

/** The weather radar and the predictive windshear as they are: "on" when one of them is on, otherwise "off" */
std::vector<PhraseId> radarResponse(const VariableReader& aircraft) {
    return {state::weatherRadarOn(aircraft) || state::predictiveWindshearOn(aircraft) ? "respOn" : "respOff"};
}

/** The minimum as briefed: "two hundred feet" */
std::vector<PhraseId> minimumResponse(const VariableReader& aircraft) {
    const auto minimum = state::briefedMinimums(aircraft);
    if (!minimum) {
        return {"respSet"};
    }
    auto result = phrases::number(*minimum);
    result.emplace_back("numFeet");
    return result;
}

/** The go-around altitude set on the FCU: "three thousand feet set" */
std::vector<PhraseId> goAroundAltitudeResponse(const VariableReader& aircraft) {
    const double altitude = state::value(aircraft, var::FcuAltitude);
    if (altitude < 100.0) {
        return {"respSet"};
    }
    auto result = phrases::number(altitude);
    result.emplace_back("numFeet");
    result.emplace_back("respSet");
    return result;
}

/** The packs as they are: on or off (both read), the briefing's packs when the aircraft does not tell */
std::vector<PhraseId> packsResponse(const VariableReader& aircraft) {
    const double pack1 = aircraft.read(var::Pack1);
    const double pack2 = aircraft.read(var::Pack2);
    if (!std::isnan(pack1) && !std::isnan(pack2)) {
        return {pack1 > 0.5 && pack2 > 0.5 ? "respOn" : (pack1 < 0.5 && pack2 < 0.5 ? "respOff" : "respSet")};
    }
    return {state::briefedPacksOff(aircraft) ? "respOff" : "respOn"};
}

/**
 * The exterior lights as they are: off, "wing lights on" (the wing lights stay on at night on the ground, they serve for the
 * inspection), otherwise on
 */
std::vector<PhraseId> exteriorLightsResponse(const VariableReader& aircraft) {
    const bool others = state::switchedOn(aircraft, var::Beacon) || state::switchedOn(aircraft, var::RunwayTurnoff) ||
                        state::value(aircraft, var::NoseLight) > 0.5 ||
                        state::value(aircraft, var::LandingLeft) > position::LandingOff + 0.5 ||
                        state::value(aircraft, var::LandingRight) > position::LandingOff + 0.5 ||
                        state::value(aircraft, var::Strobe) > 0.5;
    if (others) {
        return {"respOn"};
    }
    return {state::switchedOn(aircraft, var::WingLights) ? "respWingLightsOn" : "respOff"};
}

domain::Condition levelFlaps() {
    return [](const VariableReader& a) { return state::flapsPosition(a) > flaps::Up; };
}

Alternatives efbAlternatives() {
    return domain::alsoSaid({"stowed and connected", "stowed"});
}

}  // namespace

std::vector<domain::Checklist> normalChecklists() {
    std::vector<domain::Checklist> result;
    constexpr auto both = Responder::Both;
    constexpr auto pf = Responder::PilotFlying;

    result.push_back({checklist::CockpitPreparation, "COCKPIT PREPARATION", "cockpitPreparationChecklist",
                      "cockpitPreparationChecklistComplete",
                      {
                          fixed("A/C acceptance ... Completed (both)", "clAcceptance", both, "respCompleted"),
                          item("Fuel quantity ... __ kg / balanced", "clFuelQuantity", pf, fuelResponse, {},
                               fuelAlternatives),
                          fixed("Seat belts ... On", "clSeatBelts", pf, "respOn", state::signsOn),
                          fixed("ADIRS ... Nav", "clAdirs", pf, "respNav", state::irsNav),
                          item("Baro ref ... QNH __ (both)", "clBaroRef", both, baroResponse, {}, baroAlternatives),
                      }});

    result.push_back({checklist::BeforeStart, "BEFORE START", "beforeStartChecklist", "beforeStartChecklistComplete",
                      {
                          item("Parking brake ... On", "clParkingBrake", pf, parkingBrakeResponse,
                               state::parkingBrakeSet),
                          fixed("T.O. data ... Confirmed (both)", "clTakeoffData", both, "respConfirmed"),
                          fixed("Windows ... Closed (both)", "clWindows", both, "respClosed"),
                          fixed("PED ... Flight mode (both)", "clPed", both, "respFlightMode"),
                          fixed("Doors ... Closed and armed", "clDoors", pf, "respClosedAndArmed"),
                          fixed("Beacon ... On", "clBeacon", pf, "respOn",
                                [](const VariableReader& a) { return state::switchedOn(a, var::Beacon); }),
                      }});

    result.push_back({checklist::AfterStart, "AFTER START", "afterStartChecklist", "afterStartChecklistComplete",
                      {
                          item("Anti ice ... As required", "clAntiIce", pf, antiIceResponse),
                          fixed("ECAM status ... Checked", "clEcamStatus", pf, "respChecked"),
                          item("Pitch trim ... __ %", "clPitchTrim", pf, pitchTrimResponse),
                          fixed("Rudder trim ... Neutral", "clRudderTrim", pf, "neutral"),
                      }});

    result.push_back({checklist::Taxi, "TAXI", "taxiChecklist", "taxiChecklistComplete",
                      {
                          fixed("Flight control ... Checked (both)", "clFlightControls", both, "respChecked"),
                          item("Flaps setting ... Conf __ (both)", "clFlapSetting", both, confResponse, levelFlaps()),
                          fixed("FMA ... Read (PF) / Checked (PM)", "clFma", both, "respChecked"),
                          item("Radar & pred W/S ... On", "clRadarPredWs", pf, radarResponse,
                               [](const VariableReader& a) {
                                   return state::weatherRadarOn(a) && state::predictiveWindshearOn(a);
                               }),
                          fixed("ECAM memo ... Takeoff no blue", "clEcamMemo", pf, "respTakeoffNoBlue"),
                          fixed("EFB ... Stowed and disconnected (both)", "clEfb", both, "respStowedDisconnected", {},
                                efbAlternatives()),
                      }});

    result.push_back({checklist::LineUp, "LINE-UP", "lineUpChecklist", "lineUpChecklistComplete",
                      {
                          fixed("Cabin ... Secured for takeoff", "clCabin", pf, "respSecuredForTakeoff"),
                          fixed("T.O. runway ... Confirmed (both)", "clTakeoffRunway", both, "respConfirmed"),
                          fixed("TCAS ... TA/RA", "clTcas", pf, "respTaRa",
                                [](const VariableReader& a) { return state::tcasMode(a) == tcas::TaRa; }),
                          item("Packs 1 & 2 ... Off / as briefed", "clPacks", pf, packsResponse),
                      }});

    result.push_back({checklist::Approach, "APPROACH", "approachChecklist", "approachChecklistComplete",
                      {
                          item("Baro ref ... QNH __ (both)", "clBaroRef", both, baroResponse, {}, baroAlternatives),
                          fixed("Seat belts ... On", "clSeatBelts", pf, "respOn", state::signsOn),
                          item("Minimum ... __ (both)", "clMinimum", both, minimumResponse),
                          item("Autobrake ... As required", "clAutobrake", pf, autobrakeResponse),
                          fixed("EFB ... Stowed and disconnected (both)", "clEfb", both, "respStowedDisconnected", {},
                                efbAlternatives()),
                      }});

    result.push_back({checklist::Landing, "LANDING", "landingChecklist", "landingChecklistComplete",
                      {
                          fixed("Cabin ... Secured for landing", "clCabin", pf, "respSecuredForLanding"),
                          item("Go-around altitude ... __ ft set", "clGoAroundAltitude", pf, goAroundAltitudeResponse),
                          fixed("ECAM memo ... Landing no blue", "clEcamMemo", pf, "respLandingNoBlue"),
                      }});

    result.push_back({checklist::AfterLanding, "AFTER LANDING", "afterLandingChecklist", "afterLandingChecklistComplete",
                      {
                          item("Radar & pred W/S ... Off", "clRadarPredWs", pf, radarResponse,
                               [](const VariableReader& a) {
                                   return !state::weatherRadarOn(a) && !state::predictiveWindshearOn(a);
                               }),
                      }});

    result.push_back({checklist::Parking, "PARKING", "parkingChecklist", "parkingChecklistComplete",
                      {
                          item("Radar & pred W/S ... Off", "clRadarPredWs", pf, radarResponse,
                               [](const VariableReader& a) {
                                   return !state::weatherRadarOn(a) && !state::predictiveWindshearOn(a);
                               }),
                          item("Parking brake ... On", "clParkingBrake", pf, parkingBrakeResponse,
                               state::parkingBrakeSet),
                          fixed("Engines ... Off", "clEngines", pf, "respOff", state::enginesShutDown),
                          item("Ext lights ... Off (as required)", "clExtLights", pf, exteriorLightsResponse),
                          fixed("Fuel pumps ... Off", "clFuelPumps", pf, "respOff", state::fuelPumpsOff),
                          fixed("Y elec pump ... Off", "clYElecPump", pf, "respOff",
                                [](const VariableReader& a) { return !state::switchedOn(a, var::YellowElecPump); }),
                          fixed("PED ... Normal", "clPed", pf, "respNormal"),
                      }});

    result.push_back({checklist::Securing, "SECURING THE AIRCRAFT", "securingTheAircraftChecklist",
                      "securingTheAircraftChecklistComplete",
                      {
                          fixed("ADIRS ... Off", "clAdirs", pf, "respOff",
                                [](const VariableReader& a) {
                                    return !state::switchedOn(a, var::Irs1) && !state::switchedOn(a, var::Irs2) &&
                                           !state::switchedOn(a, var::Irs3);
                                }),
                          fixed("Oxygen ... Off", "clOxygen", pf, "respOff"),
                          fixed("Emergency exit lights ... Off", "clEmergencyExitLights", pf, "respOff"),
                          fixed("EFBs ... Stowed and disconnected (both)", "clEfb", both, "respStowedDisconnected", {},
                                efbAlternatives()),
                          fixed("Batteries ... Off", "clBatteries", pf, "respOff"),
                      }});

    return result;
}

}  // namespace vc::a32x
