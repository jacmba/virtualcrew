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
                              // the crew starts the cockpit preparation (as the 737 does)
                              FlowItem{"Cockpit preparation ... Start", 500, {}, {},
                                       {Utterance::pf("letsGetStarted"), Utterance::pm("okay")}, {}, {}},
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
                              // the fuel pumps are at the discretion of the captain (the departure fuel is his call)
                              // the flight directors for the flight, those still off (switched off after the last landing)
                              act("FD 1, 2 ... ON", 2000,
                                  [](const VariableReader& a) { return controls::efisButtonsOn(a, var::FlightDirectors); },
                                  [](const VariableReader& a) { return state::anyEfisButtonOff(a, var::FlightDirectors); }),
                              verify("ADIRS, ELEC, HYD panels ... checked", 4000),
                          }},
                     {}});

    // before start: when the captain switches the BEACON on (the push and start clearance); the first officer never touches it
    flows.push_back({Flow{flow::BeforeStart,
                          "Before start",
                          {
                              // VATSIM policy: the transponder ON (not AUTO) with the altitude reporting, from the beacon; IVAO:
                              // it stays in STBY until the line-up (unverified variables). The TCAS is not touched here
                              act("ALT RPTG ... ON", 2000, gestures(controls::xpdrAltReporting(true)),
                                  [](const VariableReader& a) {
                                      return !state::ssrPolicyIvao(a) && !state::xpdrAltReportingOn(a);
                                  }),
                              act("XPDR ... ON", 2000, gestures(controls::xpdrOperation(position::XpdrOn)),
                                  [](const VariableReader& a) {
                                      return !state::ssrPolicyIvao(a) && state::xpdrOperation(a) != position::XpdrOn;
                                  }),
                              verify("N/W STEER DISC memo ... checked (pushback)", 2000),
                          }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::BeforeStart) && state::switchedOn(c.aircraft, var::Beacon) &&
                                c.crew.isChecklistDone(checklist::CockpitPreparation);
                     }});

    // after start: the flow of the pilot monitoring (the user's notes, "After start")
    flows.push_back({Flow{flow::AfterStart,
                          "After start flow",
                          {
                              act("ENG MODE ... NORM", 2000, gestures(controls::engineModeNormal()),
                                  [](const VariableReader& a) { return !state::engineModeNormal(a); }),
                              act("APU BLEED ... OFF", 2000, gestures(controls::apuBleed(false)), whenOn(var::ApuBleed)),
                              // the anti-ice of the departure briefing (OFF if not briefed); unverified variables
                              act("ENG 1 / 2 ANTI ICE ... as briefed", 2000,
                                  [](const VariableReader& a) {
                                      return controls::engineAntiIce(state::briefedAntiIce(a) >= antiIce::Engine);
                                  },
                                  [](const VariableReader& a) {
                                      return state::engineAntiIceOn(a) != (state::briefedAntiIce(a) >= antiIce::Engine);
                                  }),
                              act("WING ANTI ICE ... as briefed", 2000,
                                  [](const VariableReader& a) {
                                      return controls::wingAntiIce(state::briefedAntiIce(a) >= antiIce::EngineAndWing);
                                  },
                                  [](const VariableReader& a) {
                                      return state::wingAntiIceOn(a) !=
                                             (state::briefedAntiIce(a) >= antiIce::EngineAndWing);
                                  }),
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
                              // weather radar for the takeoff, before the taxi checklist (unverified variables, see A32xVariables.h)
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
                              // TERRAIN ON ND of the first officer, only when its lamp reads off (unverified lamp)
                              act("TERRAIN ON ND ... ON", 2000,
                                  [](const VariableReader& a) { return controls::terrainOnNd(a); },
                                  [](const VariableReader& a) {
                                      return !std::isnan(a.read(var::TerrainOnNdFoLamp)) && !state::terrainOnNdLit(a);
                                  }),
                              // the T.O. CONFIG test and the memo come before the taxi checklist
                              act("T.O. CONFIG ... test", 3000, gestures(controls::takeoffConfigTest())),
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
                              // the first officer acknowledges the order of the captain
                              announce("Line-up ... Check", 800, "check"),
                              // IVAO policy: the transponder goes ON at the line-up (VATSIM: it has been ON since the beacon)
                              act("XPDR ... ON", 2000, gestures(controls::xpdrOperation(position::XpdrOn)),
                                  [](const VariableReader& a) { return state::xpdrOperation(a) != position::XpdrOn; }),
                              act("ALT RPTG ... ON", 2000, gestures(controls::xpdrAltReporting(true)),
                                  [](const VariableReader& a) { return !state::xpdrAltReportingOn(a); }),
                              // the TCAS, whatever the SSR policy
                              act("TCAS ... TA/RA", 2000, gestures(controls::tcasMode(tcas::TaRa)),
                                  [](const VariableReader& a) { return state::tcasMode(a) != tcas::TaRa; }),
                              act("STROBE ... ON", 2000, gestures(controls::strobe(position::StrobeOn))),
                              act("NOSE LIGHT ... T.O.", 2000, gestures(controls::noseLight(position::NoseTakeoff))),
                              // the landing lights come on with the "Takeoff" announcement (takeoff procedure)
                              // unverified: packs of the departure briefing
                              act("PACKS ... OFF (briefed)", 2000, gestures(controls::packs(false)),
                                  [](const VariableReader& a) { return state::briefedPacksOff(a); }),
                              // the chime signal to the cabin (controls::cabinChime), then the announcement as in the 737
                              act("CABIN ... Chime", 1500, gestures(controls::cabinChime())),
                              announce("CABIN ... Notify", 1500, "paSeatsForTakeoff"),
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
                              // the TCAS to STBY after landing, whatever the SSR policy
                              act("TCAS ... STBY", 2000, gestures(controls::tcasMode(tcas::Standby)),
                                  [](const VariableReader& a) { return state::tcasMode(a) != tcas::Standby; }),
                              // IVAO policy: the transponder to STBY (VATSIM: it stays ON until the parking)
                              act("XPDR ... STBY", 2000, gestures(controls::xpdrOperation(position::XpdrStandby)),
                                  [](const VariableReader& a) {
                                      return state::ssrPolicyIvao(a) && state::xpdrOperation(a) != position::XpdrStandby;
                                  }),
                              verify("ANTI ICE ... as required", 2000),
                              verify("BRAKE TEMPERATURE ... checked", 2500),
                              // the FCU and the EFIS are cleaned up, the first officer side first then the captain's, only
                              // what is on (the A/THR disengages itself at the touchdown and the autopilots are the pilot
                              // flying's: neither is touched)
                              act("FD 1, 2 ... OFF", 2000,
                                  [](const VariableReader& a) { return controls::efisButtonsOff(a, var::FlightDirectors); },
                                  [](const VariableReader& a) { return state::anyEfisButtonOn(a, var::FlightDirectors); }),
                              act("LS 1, 2 ... OFF", 2000,
                                  [](const VariableReader& a) { return controls::efisButtonsOff(a, var::LocalizerScales); },
                                  [](const VariableReader& a) { return state::anyEfisButtonOn(a, var::LocalizerScales); }),
                              act("EFIS OPTIONS ... OFF", 3500,
                                  [](const VariableReader& a) { return controls::efisButtonsOff(a, var::EfisOptions); },
                                  [](const VariableReader& a) { return state::anyEfisButtonOn(a, var::EfisOptions); }),
                              act("ADF/VOR 1, 2 ... OFF", 2000, [](const VariableReader& a) { return controls::efisNavSelectorsOff(a); },
                                  [](const VariableReader& a) { return state::efisNavSelectorOn(a); }),
                              // the APU: the master, then START 20 s later (the flap needs its time); nothing when the
                              // captain has the master on already
                              act("APU MASTER ... ON, START", 24000, gestures(controls::apuMasterAndStart()),
                                  [](const VariableReader& a) { return !state::switchedOn(a, var::ApuMaster); }),
                          }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::AfterLanding); }});

    // taxi lights off: on request of the pilot flying ("Taxi lights off", offered once the after landing checklist is done)
    flows.push_back({Flow{flow::TaxiLightsOff,
                          "Taxi lights off",
                          {
                              act("NOSE LIGHT ... OFF", 1500, gestures(controls::noseLight(position::Off)),
                                  [](const VariableReader& a) { return state::value(a, var::NoseLight) != position::Off; }),
                              act("RWY TURN OFF ... OFF", 1500, gestures(controls::runwayTurnoff(false)),
                                  [](const VariableReader& a) { return state::switchedOn(a, var::RunwayTurnoff); }),
                          }},
                     {}});

    // parking brake set: the APU bleed supplies the cabin once the engines are shut down (when the APU is available)
    flows.push_back({Flow{flow::ParkingApuBleed,
                          "APU bleed",
                          {
                              act("APU BLEED ... ON", 2000, gestures(controls::apuBleed(true)),
                                  [](const VariableReader& a) {
                                      return state::apuAvailable(a) && !state::switchedOn(a, var::ApuBleed);
                                  }),
                          }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::Parking) && state::parkingBrakeSet(c.aircraft) &&
                                state::apuAvailable(c.aircraft);
                     }});

    // shutdown: once the captain has shut the engines down and switched the BEACON off (the fuel pumps feed the engines
    // until then). The wing lights stay on at night until the aircraft is secured
    flows.push_back({Flow{flow::Shutdown,
                          "Shutdown flow",
                          {
                              act("FUEL PUMPS ... OFF", 4000, gestures(controls::fuelPumpsOff()),
                                  [](const VariableReader& a) { return !state::fuelPumpsOff(a); }),
                              act("SEAT BELTS ... OFF", 2000, gestures(controls::signs(false)),
                                  [](const VariableReader& a) { return state::signsOn(a); }),
                              act("Y ELEC PUMP ... OFF", 2000, gestures(controls::yellowElecPump(false)),
                                  whenOn(var::YellowElecPump)),
                              act("NOSE LIGHT ... OFF", 2000, gestures(controls::noseLight(position::Off)),
                                  [](const VariableReader& a) { return state::value(a, var::NoseLight) != position::Off; }),
                              act("RWY TURN OFF ... OFF", 2000, gestures(controls::runwayTurnoff(false)),
                                  [](const VariableReader& a) { return state::switchedOn(a, var::RunwayTurnoff); }),
                              // the transponder to STBY at the parking (the IVAO policy did it after landing)
                              act("XPDR ... STBY", 2000, gestures(controls::xpdrOperation(position::XpdrStandby)),
                                  [](const VariableReader& a) { return state::xpdrOperation(a) != position::XpdrStandby; }),
                          }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::Parking) && state::enginesShutDown(c.aircraft) &&
                                !state::switchedOn(c.aircraft, var::Beacon);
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
