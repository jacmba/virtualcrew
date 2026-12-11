#include "A32xFlows.h"

#include <cmath>

#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/a32x/checklists/A32xChecklists.h"

namespace vc::a32x {

using domain::FlightPhase;
using domain::Flow;
using domain::FlowDefinition;
using domain::FlowItem;
using domain::Gestures;
using domain::SopContext;
using domain::VariableReader;
using domain::Utterance;
using domain::verify;

namespace {

constexpr double TEN_THOUSAND_FEET = 10000.0;

using Gets = std::function<Gestures(const VariableReader&)>;

FlowItem act(std::string item, int durationMs, Gets actions, domain::Condition condition = {}) {
    return FlowItem{std::move(item), durationMs, std::move(condition), std::move(actions), {}, {}, {}};
}

/** An item the PM says aloud: it takes `durationMs` and has no gestures */
FlowItem announce(std::string item, int durationMs, domain::PhraseId phrase) {
    return FlowItem{std::move(item), durationMs, {}, {}, {Utterance::pm(std::move(phrase))}, {}, {}};
}

Gets gestures(Gestures fixed) {
    return [fixed = std::move(fixed)](const VariableReader&) { return fixed; };
}

bool inPhase(const SopContext& context, FlightPhase phase) {
    return context.crew.phase() == phase;
}

bool inFlightPhase(const SopContext& context) {
    const auto phase = context.crew.phase();
    return phase == FlightPhase::Takeoff || phase == FlightPhase::AfterTakeoff || phase == FlightPhase::Climb ||
           phase == FlightPhase::Cruise || phase == FlightPhase::GoAround;
}

/** The condition of an item which is only performed when a switch is on */
domain::Condition whenOn(std::string_view variable) {
    return [variable](const VariableReader& a) { return state::switchedOn(a, variable); };
}

domain::Condition whenOff(std::string_view variable) {
    return [variable](const VariableReader& a) { return !state::switchedOn(a, variable); };
}

}  // namespace

std::vector<FlowDefinition> pilotMonitoringFlows() {
    std::vector<FlowDefinition> flows;

    // Preliminary cockpit preparation and cockpit preparation: what the Fenix switches allow
    flows.push_back({Flow{flow::CockpitPreparation,
                          "Cockpit preparation",
                          {
                              act("BAT 1, 2 ... AUTO", 2000, gestures(controls::batteries(true))),
                              // the ground power, when the GPU is connected and not supplying yet (unverified lamps).
                              // The APU is the captain's: the first officer does not start it
                              act("EXT PWR ... ON", 2000, gestures(controls::extPwrPress()),
                                  [](const VariableReader& a) { return state::extPwrAvailable(a); }),
                              act("ENG MODE ... NORM", 2000, gestures(controls::engineModeNormal()),
                                  [](const VariableReader& a) { return !state::engineModeNormal(a); }),
                              act("IRS 1, 2, 3 ... NAV", 3000, gestures(controls::irsNav())),
                              // the seat belts are the captain's; the NO SMOKING selector order is unverified
                              act("NO SMOKING ... AUTO", 2000, gestures(controls::noSmokingAuto()),
                                  [](const VariableReader& a) { return !state::noSmokingAuto(a); }),
                              // unverified variables, see A32xVariables.h
                              act("FUEL PUMPS ... ON", 4000, gestures(controls::fuelPumps(true))),
                              verify("ADIRS, ELEC, HYD panels ... checked", 4000),
                          }},
                     {}});

    // before start, below the line: beacon ON at the push and start clearance
    flows.push_back({Flow{flow::BeforeStart,
                          "Before start",
                          {
                              act("BEACON ... ON", 2000, gestures(controls::beacon(true))),
                              // VATSIM policy: the TCAS is armed before the start
                              act("TCAS ... TA/RA", 2000, gestures(controls::tcasMode(tcas::TaRa)),
                                  [](const VariableReader& a) {
                                      return !state::ssrPolicyIvao(a) && state::tcasMode(a) != tcas::TaRa;
                                  }),
                              // unverified: altitude reporting on, the transponder to AUTO from STBY
                              act("ALT RPTG ... ON", 2000, gestures(controls::xpdrAltReporting(true)),
                                  [](const VariableReader& a) { return !state::xpdrAltReportingOn(a); }),
                              act("XPDR ... AUTO", 2000, gestures(controls::xpdrOperation(position::XpdrAuto)),
                                  [](const VariableReader& a) { return state::xpdrOperation(a) == position::XpdrStandby; }),
                          }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::BeforeStart) && c.crew.isChecklistDone(checklist::BeforeStartAbove);
                     }});

    // after start: the flow of the pilot monitoring (the user's notes, "After start")
    flows.push_back({Flow{flow::AfterStart,
                          "After start flow",
                          {
                              act("ENG MODE ... NORM", 2000, gestures(controls::engineModeNormal()),
                                  [](const VariableReader& a) { return !state::engineModeNormal(a); }),
                              act("APU BLEED ... OFF", 2000, gestures(controls::apuBleed(false)), whenOn(var::ApuBleed)),
                              verify("ENG / WING ANTI ICE ... as required", 2000),
                              act("APU MASTER ... OFF", 2000, gestures(controls::apuMaster(false)), whenOn(var::ApuMaster)),
                              act("GROUND SPOILERS ... ARM", 2000, gestures(controls::speedbrakeArm(true)),
                                  [](const VariableReader& a) { return !state::groundSpoilersArmed(a); }),
                              verify("RUDDER TRIM ... neutral", 2000),
                              // the takeoff configuration of the departure briefing
                              act("FLAPS ... takeoff position", 2500,
                                  [](const VariableReader& a) { return controls::flaps(*state::briefedTakeoffConf(a)); },
                                  [](const VariableReader& a) {
                                      const auto conf = state::briefedTakeoffConf(a);
                                      return conf && state::flapsPosition(a) != *conf;
                                  }),
                              // MAX for a rejected takeoff (the landing autobrake is set by the Gear down flow); the
                              // button is only clicked when its lamp is not lit already
                              act("AUTOBRAKE ... MAX", 2000,
                                  [](const VariableReader& a) { return controls::autobrake(2, a); },
                                  [](const VariableReader& a) { return state::autobrakeLevel(a) != 3; }),
                              // TERRAIN ON ND of the first officer, only when its lamp reads off (unverified lamp)
                              act("TERRAIN ON ND ... ON", 2000,
                                  [](const VariableReader& a) { return controls::terrainOnNd(a); },
                                  [](const VariableReader& a) {
                                      return !std::isnan(a.read(var::TerrainOnNdFoLamp)) && !state::terrainOnNdLit(a);
                                  }),
                              verify("PITCH TRIM ... set", 2000),
                              verify("STATUS / N/W STEER DISC memo ... checked", 2500),
                          }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::AfterStart); }});

    // on request of the pilot flying ("Clear on the left", the primary button of A32xSop), the PM answers "Clear on the right"
    flows.push_back({Flow{flow::TaxiLights,
                          "Taxi lights",
                          {
                              announce("Clear on the right", 1000, "clearRight"),
                              act("NOSE LIGHT ... TAXI", 1500, gestures(controls::noseLight(position::NoseTaxi)),
                                  [](const VariableReader& a) { return state::value(a, var::NoseLight) != position::NoseTaxi; }),
                              act("RWY TURN OFF ... ON", 1500, gestures(controls::runwayTurnoff(true)),
                                  [](const VariableReader& a) { return !state::switchedOn(a, var::RunwayTurnoff); }),
                          }},
                     {}});

    // started by the primary button before the line-up
    flows.push_back({Flow{flow::LineUp,
                          "Line-up flow",
                          {
                              act("TCAS ... TA/RA", 2000, gestures(controls::tcasMode(tcas::TaRa)),
                                  [](const VariableReader& a) { return state::tcasMode(a) != tcas::TaRa; }),
                              act("XPDR ... ON", 2000, gestures(controls::xpdrOperation(position::XpdrOn)),
                                  [](const VariableReader& a) { return state::xpdrOperation(a) != position::XpdrOn; }),
                              act("STROBE ... ON", 2000, gestures(controls::strobe(position::StrobeOn))),
                              act("NOSE LIGHT ... T.O.", 2000, gestures(controls::noseLight(position::NoseTakeoff))),
                              act("LANDING LIGHTS ... ON", 2500, gestures(controls::landingLights(true))),
                              // weather radar for the takeoff (unverified variables, see A32xVariables.h)
                              act("WEATHER RADAR ... SYS 1", 1500, gestures(controls::weatherRadarSys(position::RadarSys1)),
                                  [](const VariableReader& a) { return state::weatherRadarSys(a) != position::RadarSys1; }),
                              act("PRED W/S ... AUTO", 1500, gestures(controls::weatherRadarPredictiveWindshear(true)),
                                  [](const VariableReader& a) { return !state::switchedOn(a, var::PredictiveWindshear); }),
                              act("MULTISCAN ... AUTO", 1500, gestures(controls::weatherRadarMultiscan(true)),
                                  [](const VariableReader& a) { return !state::switchedOn(a, var::WeatherRadarMultiscan); }),
                              // GCS: written to AUTO only when it reads off (the variable may be momentary)
                              act("GCS ... AUTO", 1500, gestures(controls::weatherRadarGcsAuto()),
                                  [](const VariableReader& a) {
                                      const double gcs = a.read(var::WeatherRadarGcs);
                                      return !std::isnan(gcs) && gcs < 0.5;
                                  }),
                              // unverified: packs of the departure briefing
                              act("PACKS ... OFF (briefed)", 2000, gestures(controls::packs(false)),
                                  [](const VariableReader& a) { return state::briefedPacksOff(a); }),
                              act("T.O. CONFIG ... test", 3000, gestures(controls::takeoffConfigTest())),
                          }},
                     {}});

    flows.push_back({Flow{flow::GearUpLights,
                          "Gear up",
                          {
                              act("PACKS ... ON (briefed off)", 2000, gestures(controls::packs(true)),
                                  [](const VariableReader& a) { return state::briefedPacksOff(a); }),
                          }},
                     [](const SopContext& c) {
                         return inFlightPhase(c) && state::airborne(c.aircraft) && !state::gearDown(c.aircraft);
                     }});

    // flaps zero: the clean configuration. The nose and runway turnoff lights stay on until here, and the ground spoilers
    // are disarmed by the PM (the spoiler simvars do not follow the Fenix: its lever variable is read)
    flows.push_back({Flow{flow::CleanConfiguration,
                          "Flaps zero",
                          {
                              act("GROUND SPOILERS ... DISARM", 1500, gestures(controls::speedbrakeRetract()),
                                  [](const VariableReader& a) { return state::groundSpoilersArmed(a); }),
                              act("NOSE LIGHT ... OFF", 1500, gestures(controls::noseLight(position::Off)),
                                  [](const VariableReader& a) { return state::value(a, var::NoseLight) != position::Off; }),
                              act("RWY TURN OFF ... OFF", 1500, gestures(controls::runwayTurnoff(false)),
                                  [](const VariableReader& a) { return state::switchedOn(a, var::RunwayTurnoff); }),
                          }},
                     [](const SopContext& c) {
                         return inFlightPhase(c) && state::airborne(c.aircraft) && !state::gearDown(c.aircraft) &&
                                state::flapsPosition(c.aircraft) == flaps::Up;
                     }});

    flows.push_back({Flow{flow::ClimbTenThousand,
                          "Ten thousand feet (climb)",
                          {
                              act("LANDING LIGHTS ... RETRACT", 2500, gestures(controls::landingLightsRetract())),
                              act("WING LIGHTS ... OFF", 1500, gestures(controls::wingLights(false)), whenOn(var::WingLights)),
                              verify("SEAT BELTS ... as required", 2000),
                          }},
                     [](const SopContext& c) {
                         return inFlightPhase(c) && state::airborne(c.aircraft) &&
                                state::value(c.aircraft, var::IndicatedAltitude) > TEN_THOUSAND_FEET;
                     }});

    flows.push_back({Flow{flow::DescentTenThousand,
                          "Ten thousand feet (descent)",
                          {
                              act("LANDING LIGHTS ... ON", 2500, gestures(controls::landingLights(true))),
                              // at night only: the wing lights are not needed by day
                              act("WING LIGHTS ... ON (night)", 1500, gestures(controls::wingLights(true)),
                                  [](const VariableReader& a) {
                                      return state::night(a) && !state::switchedOn(a, var::WingLights);
                                  }),
                              act("SEAT BELTS ... ON", 2000, gestures(controls::signs(true))),
                          }},
                     [](const SopContext& c) {
                         return (inPhase(c, FlightPhase::Descent) || inPhase(c, FlightPhase::Approach)) &&
                                state::value(c.aircraft, var::IndicatedAltitude) < TEN_THOUSAND_FEET;
                     }});

    // gear down: nose and turn off lights, ground spoilers armed, the autobrake as briefed
    flows.push_back({Flow{flow::GearDownConfiguration,
                          "Gear down",
                          {
                              act("NOSE LIGHT ... T.O.", 2000, gestures(controls::noseLight(position::NoseTakeoff))),
                              act("RWY TURN OFF ... ON", 2000, gestures(controls::runwayTurnoff(true))),
                              act("GROUND SPOILERS ... ARM", 2500, gestures(controls::speedbrakeArm(true)),
                                  [](const VariableReader& a) { return !state::groundSpoilersArmed(a); }),
                              act("AUTOBRAKE ... as briefed", 2000,
                                  [](const VariableReader& a) { return controls::autobrake(state::briefedAutobrake(a) - 1, a); },
                                  [](const VariableReader& a) {
                                      const int level = state::briefedAutobrake(a);
                                      return level > 0 && state::autobrakeLevel(a) != level;
                                  }),
                          }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::Approach) && state::gearDown(c.aircraft);
                     }});

    // after landing: started once the pilot flying has disarmed the ground spoilers (the SOP waits for it)
    flows.push_back({Flow{flow::AfterLanding,
                          "After landing flow",
                          {
                              act("STROBE ... AUTO", 2000, gestures(controls::strobe(position::StrobeAuto))),
                              act("LANDING LIGHTS ... RETRACT", 2500, gestures(controls::landingLightsRetract())),
                              act("NOSE LIGHT ... TAXI", 2000, gestures(controls::noseLight(position::NoseTaxi))),
                              // unverified radar variables
                              act("WEATHER RADAR ... OFF", 2000, gestures(controls::weatherRadarSys(position::RadarOff)),
                                  [](const VariableReader& a) { return state::weatherRadarSys(a) != position::RadarOff; }),
                              act("PRED W/S ... OFF", 2000, gestures(controls::predictiveWindshear(false)),
                                  whenOn(var::PredictiveWindshear)),
                              act("ENG MODE ... NORM", 2000, gestures(controls::engineModeNormal()),
                                  [](const VariableReader& a) { return !state::engineModeNormal(a); }),
                              act("FLAPS ... RETRACT", 2500, gestures(controls::flaps(flaps::Up)),
                                  [](const VariableReader& a) { return state::flapsPosition(a) != flaps::Up; }),
                              // IVAO policy: STBY after landing
                              act("TCAS ... STBY", 2000, gestures(controls::tcasMode(tcas::Standby)),
                                  [](const VariableReader& a) {
                                      return state::ssrPolicyIvao(a) && state::tcasMode(a) != tcas::Standby;
                                  }),
                              // VATSIM policy: the transponder to AUTO; IVAO: STBY
                              act("XPDR ... AUTO", 2000, gestures(controls::xpdrOperation(position::XpdrAuto)),
                                  [](const VariableReader& a) {
                                      return !state::ssrPolicyIvao(a) && state::xpdrOperation(a) != position::XpdrAuto;
                                  }),
                              act("XPDR ... STBY", 2000, gestures(controls::xpdrOperation(position::XpdrStandby)),
                                  [](const VariableReader& a) {
                                      return state::ssrPolicyIvao(a) && state::xpdrOperation(a) != position::XpdrStandby;
                                  }),
                              act("APU ... START", 4000, gestures(controls::apuStart()), whenOff(var::ApuMaster)),
                              verify("ANTI ICE ... as required", 2000),
                              verify("BRAKE TEMPERATURE ... checked", 2500),
                          }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::AfterLanding); }});

    flows.push_back({Flow{flow::Shutdown,
                          "Shutdown flow",
                          {
                              act("APU BLEED ... ON", 2000, gestures(controls::apuBleed(true)),
                                  [](const VariableReader& a) {
                                      return state::switchedOn(a, var::ApuMaster) && !state::switchedOn(a, var::ApuBleed);
                                  }),
                              act("BEACON ... OFF", 2000, gestures(controls::beacon(false))),
                              act("WING LIGHTS ... OFF", 2000, gestures(controls::wingLights(false))),
                              act("NOSE LIGHT ... OFF", 2000, gestures(controls::noseLight(0))),
                              act("RWY TURN OFF ... OFF", 2000, gestures(controls::runwayTurnoff(false))),
                              act("SEAT BELTS ... OFF", 2000, gestures(controls::signs(false))),
                              // unverified variables
                              act("FUEL PUMPS ... OFF", 4000, gestures(controls::fuelPumps(false))),
                              // VATSIM policy: STBY at the parking
                              act("TCAS ... STBY", 2000, gestures(controls::tcasMode(tcas::Standby)),
                                  [](const VariableReader& a) {
                                      return !state::ssrPolicyIvao(a) && state::tcasMode(a) != tcas::Standby;
                                  }),
                              act("XPDR ... STBY", 2000, gestures(controls::xpdrOperation(position::XpdrStandby)),
                                  [](const VariableReader& a) { return state::xpdrOperation(a) != position::XpdrStandby; }),
                          }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::Parking) && state::enginesShutDown(c.aircraft);
                     }});

    flows.push_back({Flow{flow::Secure,
                          "Secure flow",
                          {
                              verify("SLATS / FLAPS ... retracted", 2000),
                              act("ADIRS ... OFF", 2500, gestures(controls::irsOff())),
                              act("STROBE ... OFF", 1500, gestures(controls::strobe(position::Off))),
                              act("WING LIGHTS ... OFF", 1500, gestures(controls::wingLights(false))),
                              act("SIGNS ... OFF", 2000, gestures(controls::signs(false))),
                              act("NO SMOKING ... OFF", 2000, gestures(controls::noSmokingOff()),
                                  [](const VariableReader& a) { return !state::noSmokingOff(a); }),
                              act("APU BLEED ... OFF", 2000, gestures(controls::apuBleed(false)), whenOn(var::ApuBleed)),
                              act("APU MASTER ... OFF", 2000, gestures(controls::apuMaster(false)), whenOn(var::ApuMaster)),
                              verify("OXYGEN / EMER EXIT LIGHTS ... OFF", 2500),
                              // the batteries stay on: the pilot switches them off after the checklist
                          }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::Securing); }});

    return flows;
}

std::vector<domain::PreflightEvent> preflightSchedule() {
    return {{0, flow::CockpitPreparation}};
}

}  // namespace vc::a32x
