#include "B38mFlows.h"

#include "aircraft/b38m/B38mControls.h"
#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/checklists/B38mChecklists.h"
#include "aircraft/b38m/procedures/TakeoffProcedure.h"

namespace vc::b38m {

using domain::CockpitActions;
using domain::FlightPhase;
using domain::Flow;
using domain::FlowDefinition;
using domain::FlowItem;
using domain::SopContext;
using domain::Utterance;
using domain::VariableReader;
using domain::verify;

namespace {

constexpr domain::TimeMs MINUTE_MS = 60 * 1000;
/** Altitude of the lights and cabin changes in climb and descent, in feet */
constexpr double TEN_THOUSAND_FEET = 10000.0;
/** Time the APU switch is held at START, in ms */
constexpr int APU_START_HOLD_MS = 3000;

domain::Gestures asGestures(domain::Gestures gestures) {
    return gestures;
}

/** Actions of a single control movement (e.g. the MCP altitude) */
domain::Gestures asGestures(CockpitActions actions) {
    return domain::oneGesture(std::move(actions));
}

/** The actions are performed at the start of the item, which then lasts `durationMs` (at least its gestures) */
template <typename Actions>
FlowItem act(std::string item, int durationMs, Actions actions, domain::Condition condition = {}) {
    return FlowItem{std::move(item),
                    durationMs,
                    std::move(condition),
                    [actions = std::move(actions)](const VariableReader& a) { return asGestures(actions(a)); },
                    {},
                    {},
                    {}};
}

FlowItem announce(std::string item, int durationMs, domain::PhraseId phrase) {
    return FlowItem{std::move(item), durationMs, {}, {}, {Utterance::pm(std::move(phrase))}, {}, {}};
}

bool inPhase(const SopContext& context, FlightPhase phase) {
    return context.crew.phase() == phase;
}

/**
 * Pushes (or turns) a test switch, holds it and releases it. The first item is the time to reach the switch. During
 * the second item the test position is sent repeatedly, because the switches are spring-loaded in the simulator and
 * would return to neutral otherwise; the neutral position is set at its end.
 */
std::vector<FlowItem> holdTest(const std::string& item, std::string_view variable, int testPosition,
                               int neutralPosition, int holdMs = test::HoldMs) {
    FlowItem hold = verify(item + " (hold)", holdMs);
    hold.holdActions = [variable, testPosition](const VariableReader&) {
        return domain::flatten(controls::selector(variable, testPosition));
    };
    hold.release = [variable, neutralPosition](const VariableReader&) {
        return domain::flatten(controls::selector(variable, neutralPosition));
    };
    std::vector<FlowItem> items;
    items.push_back(verify(item, 1500));
    items.push_back(std::move(hold));
    return items;
}

/**
 * Starts the APU when it is off. The switch is spring-loaded from START to ON in the simulator: START is sent
 * repeatedly while holding, then the switch is set to ON.
 */
std::vector<FlowItem> startApu() {
    const auto apuOff = [](const VariableReader& a) { return !state::apuOn(a); };
    FlowItem hold = verify("APU ... START (hold)", APU_START_HOLD_MS);
    hold.condition = [](const VariableReader& a) { return a.read(var::ApuSwitch) != apu::On; };
    hold.holdActions = [](const VariableReader&) { return domain::flatten(controls::apuStart()); };
    // evaluated when the hold starts and again at its end, when the switch is at START
    hold.release = [](const VariableReader&) { return domain::flatten(controls::selector(var::ApuSwitch, apu::On)); };
    std::vector<FlowItem> items;
    items.push_back(FlowItem{"APU ... START", 2500, apuOff, {}, {}, {}, {}});
    items.push_back(std::move(hold));
    return items;
}

std::vector<FlowItem> pushTest(const std::string& item, std::string_view variable) {
    return holdTest(item, variable, test::Pushed, test::Released);
}

void append(std::vector<FlowItem>& items, std::vector<FlowItem> more) {
    items.insert(items.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
}

/** Engine and APU fire detection, extinguishers and cargo fire tests */
std::vector<FlowItem> fireTests() {
    std::vector<FlowItem> items;
    append(items, holdTest("Fire detection test ... OVHT/FIRE", var::FireDetectionTest, test::FireOverheatFire,
                           test::FireNeutral));
    append(items, holdTest("Fire detection test ... FAULT/INOP", var::FireDetectionTest, test::FireFaultInop,
                           test::FireNeutral));
    append(items, holdTest("Extinguisher test ... 1", var::ExtinguisherTest, test::ExtinguisherEngine1,
                           test::ExtinguisherNeutral));
    append(items, holdTest("Extinguisher test ... 2", var::ExtinguisherTest, test::ExtinguisherEngine2,
                           test::ExtinguisherNeutral));
    append(items, pushTest("Cargo fire test ... Push", var::CargoFireTest));
    return items;
}

Flow preliminaryPreflight() {
    Flow result{flow::PreliminaryPreflight,
            "Preliminary preflight",
            {
                // the crew starts the cockpit preparation
                FlowItem{"Cockpit preparation ... Start", 500, {}, {},
                         {Utterance::pf("letsGetStarted"), Utterance::pm("okay")}},
                act("IRS mode selectors ... NAV", 4000, [](const VariableReader&) { return controls::irs(irs::Nav); },
                    [](const VariableReader& a) { return !state::irsAt(a, irs::Nav); }),
                act("Battery switch ... ON, guard closed", 2500, [](const VariableReader&) { return controls::battery(true); },
                    [](const VariableReader& a) { return !state::batteryOn(a); }),
                act("Ground power ... ON", 2500, [](const VariableReader&) { return controls::groundPowerOn(); }),
                verify("Electrical power ... Established", 3000),
                act("Position lights ... STEADY", 2000,
                    [](const VariableReader&) { return controls::positionLight(positionLight::Steady); },
                    [](const VariableReader& a) { return state::positionLight(a) != positionLight::Steady; }),
                act("Emergency exit lights ... ARMED, guard closed", 2500,
                    [](const VariableReader&) { return controls::emergencyExitLights(exitLights::Armed); },
                    [](const VariableReader& a) { return state::selector(a, var::EmergencyExitLights) != exitLights::Armed; }),
            }};
    append(result.items, fireTests());
    append(result.items, {verify("Flight deck door ... Check", 2500),
                          verify("Oxygen and emergency equipment ... Check", 5000)});
    return result;
}

/** FLT ALT and LAND ALT as briefed, when the takeoff briefing has been performed and they differ */
FlowItem setPressurization() {
    return act(
        "Pressurization ... FLT ALT and LAND ALT set", 3000,
        [](const VariableReader& a) {
            const int flight = state::briefedFlightAltitude(a).value_or(state::selector(a, var::FlightAltitude));
            const int landing = state::briefedLandingAltitude(a).value_or(state::selector(a, var::LandingAltitude));
            return controls::pressurization(flight, landing);
        },
        [](const VariableReader& a) {
            return (state::briefedFlightAltitude(a) || state::briefedLandingAltitude(a)) &&
                   !state::pressurizationSet(a);
        });
}

/** MCP altitude, heading bug and altimeters as briefed in the takeoff briefing, when it has been performed */
FlowItem setMcpAltitude() {
    return act("MCP altitude ... Initial altitude", 2000,
               [](const VariableReader& a) { return controls::mcpAltitude(state::briefedInitialAltitude(a).value_or(0)); },
               [](const VariableReader& a) { return !state::mcpAltitudeSet(a); });
}

FlowItem setHeadingBug() {
    return act("Heading bug ... Runway heading", 2000,
               [](const VariableReader& a) { return controls::headingBug(state::briefedRunwayHeading(a).value_or(0)); },
               [](const VariableReader& a) { return !state::headingBugSet(a); });
}

FlowItem setAltimeters() {
    return act("Altimeters ... QNH", 2500,
               [](const VariableReader& a) { return controls::altimeters(state::briefedQnh(a).value_or(1013.0)); },
               [](const VariableReader& a) { return !state::altimetersSet(a); });
}

Flow overheadPreflight() {
    std::vector<FlowItem> aftOverhead;
    append(aftOverhead, pushTest("Voice recorder test ... Push", var::VoiceRecorderTest));
    append(aftOverhead, pushTest("Mach/airspeed warning test 1 ... Push", var::MachAirspeedTest1));
    append(aftOverhead, pushTest("Mach/airspeed warning test 2 ... Push", var::MachAirspeedTest2));
    append(aftOverhead, pushTest("Stall warning test 1 ... Push", var::StallWarningTest1));
    append(aftOverhead, pushTest("Stall warning test 2 ... Push", var::StallWarningTest2));

    Flow result{flow::OverheadPreflight,
            "First officer preflight: overhead panel",
            {
                verify("Flight control panel ... Check", 4000),
                verify("Fuel panel ... Check", 3000),
                verify("Electrical panel ... Check", 3000),
                act("CAB/UTIL and IFE/PASS SEATS ... ON", 2000,
                    [](const VariableReader&) { return controls::cabinPower(true); },
                    [](const VariableReader& a) { return !state::cabinPowerOn(a); }),
                act("Probe heat ... OFF", 2000, [](const VariableReader&) { return controls::probeHeat(false); },
                    [](const VariableReader& a) { return !state::probeHeatOff(a); }),
                act("Window heat ... ON", 2000, [](const VariableReader&) { return controls::windowHeat(true); },
                    [](const VariableReader& a) { return !state::windowHeatOn(a); }),
                act("Wing and engine anti-ice ... OFF", 2000,
                    [](const VariableReader&) { return controls::antiIce(antiIce::Off); },
                    [](const VariableReader& a) { return state::antiIce(a) != antiIce::Off; }),
                act("Engine hydraulic pumps ... ON", 2000,
                    [](const VariableReader&) { return controls::engineHydraulicPumps(true); },
                    [](const VariableReader& a) {
                        return !state::switchesOn(a, {var::HydEngine1Pump, var::HydEngine2Pump});
                    }),
                act("Electric hydraulic pumps ... OFF", 2000,
                    [](const VariableReader&) { return controls::electricHydraulicPumps(false); },
                    [](const VariableReader& a) {
                        return !state::switchesOff(a, {var::HydElectric1Pump, var::HydElectric2Pump});
                    }),
                verify("Air conditioning panel ... Set", 3000),
            }};
    result.items.insert(result.items.begin(), std::make_move_iterator(aftOverhead.begin()),
                        std::make_move_iterator(aftOverhead.end()));
    // tests of the panels set above, then the remaining items
    append(result.items, pushTest("Duct overheat test ... Push", var::DuctOverheatTest));
    append(result.items, holdTest("Window heat test ... OVHT", var::WindowHeatTest, test::WindowOverheat,
                                  test::WindowNeutral));
    append(result.items, holdTest("Window heat test ... PWR TEST", var::WindowHeatTest, test::WindowPowerTest,
                                  test::WindowNeutral));
    append(result.items, pushTest("TAT test ... Push", var::TatTest));
    append(result.items, {
                             setPressurization(),
                             verify("Lighting panel ... Set", 2500),
                             verify("Ignition select switch ... IGN L or R", 2000),
                             verify("Engine start switches ... OFF", 2000),
                         });
    return result;
}

Flow forwardPanelPreflight() {
    Flow result{flow::ForwardPanelPreflight,
            "First officer preflight: forward panel",
            {
                verify("Oxygen ... Test and set", 4000),
                verify("Clock ... Set", 2000),
                verify("EFIS control panel ... Set", 3000),
                verify("Mode control panel ... Check", 3000),
                verify("Flight instruments ... Check", 3000),
                verify("Landing gear panel ... Check", 2000),
                verify("Ground proximity panel ... Check", 2000),
            }};
    // MCP and altimeters, if the takeoff briefing has already been performed
    result.items.insert(result.items.begin() + 4, {setMcpAltitude(), setHeadingBug(), setAltimeters()});
    // master lights TEST held, then BRT
    auto lights = holdTest("Master lights ... TEST", var::MasterLights, test::LightsTest, test::LightsBright);
    result.items.insert(result.items.begin(), std::make_move_iterator(lights.begin()),
                        std::make_move_iterator(lights.end()));
    return result;
}

Flow pedestalPreflight() {
    return {flow::PedestalPreflight,
            "First officer preflight: pedestal",
            {
                verify("Weather radar ... Test, then OFF", 4000),
                verify("Radio tuning panels ... Set", 3000),
                verify("Audio control panel ... Set", 2000),
                act("Transponder panel ... STBY, TCAS N, TA/RA", 2500,
                    [](const VariableReader&) { return controls::transponderPreflight(); }),
                verify("FMC CDU ... Check and crosscheck", 6000),
            }};
}

}  // namespace

std::vector<FlowDefinition> pilotMonitoringFlows() {
    std::vector<FlowDefinition> flows;

    // preflight: started by the preflight schedule
    flows.push_back({preliminaryPreflight(), {}});
    flows.push_back({{flow::ExteriorInspectionOut,
                      "Exterior inspection",
                      {announce("Exterior inspection ... Go out", 2000, "walkaroundGoingOut")}},
                     {}});
    flows.push_back({{flow::ExteriorInspectionBack,
                      "Exterior inspection",
                      {announce("Exterior inspection ... Completed", 2000, "walkaroundBack")}},
                     {}});
    flows.push_back({overheadPreflight(), {}});
    flows.push_back({forwardPanelPreflight(), {}});
    flows.push_back({pedestalPreflight(), {}});

    // before start: once the before start checklist is done and the beacon is on
    flows.push_back({{flow::BeforeStart,
                      "Before start",
                      {
                          verify("Doors ... Closed", 2000),
                          act("Electric hydraulic pumps ... ON", 2000,
                              [](const VariableReader&) { return controls::electricHydraulicPumps(true); },
                              [](const VariableReader& a) {
                                  return !state::switchesOn(a, {var::HydElectric1Pump, var::HydElectric2Pump});
                              }),
                          setPressurization(),
                          setMcpAltitude(),
                          setHeadingBug(),
                          setAltimeters(),
                          act("Transponder ... TA/RA (SSR policy VATSIM)", 2500,
                              [](const VariableReader&) { return controls::transponderTaRa(true); },
                              [](const VariableReader& a) { return !state::ssrPolicyIvao(a) && !state::transponderTaRa(a); }),
                      }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::BeforeStart) && c.crew.isChecklistDone(checklist::BeforeStart) &&
                                c.aircraft.isOn(var::BeaconLight);
                     }});

    // before taxi: once both engines are started
    flows.push_back({{flow::BeforeTaxi,
                      "Before taxi",
                      {
                          verify("Generators 1 and 2 ... ON", 2500),
                          act("Probe heat ... ON", 2000, [](const VariableReader&) { return controls::probeHeat(true); },
                              [](const VariableReader& a) { return !state::probeHeatOn(a); }),
                          act("Engine start switches ... CONT", 2000,
                              [](const VariableReader&) { return controls::engineStartSwitches(ignition::Continuous); },
                              [](const VariableReader& a) { return !state::engineStartSwitchesAt(a, ignition::Continuous); }),
                          act("Wing and engine anti-ice ... As briefed", 2000,
                              [](const VariableReader& a) { return controls::antiIce(state::briefedAntiIce(a)); },
                              [](const VariableReader& a) { return state::antiIce(a) != state::briefedAntiIce(a); }),
                          verify("Pack switches ... AUTO", 2000),
                          verify("Isolation valve switch ... AUTO", 2000),
                          verify("APU bleed air switch ... OFF", 2000),
                          act("APU switch ... OFF", 2000, [](const VariableReader&) { return controls::apuOff(); },
                              [](const VariableReader& a) { return state::apuOn(a); }),
                          act("Flaps ... Set takeoff flaps", 3000,
                              [](const VariableReader& a) { return controls::flaps(state::briefedTakeoffFlaps(a)); },
                              [](const VariableReader& a) {
                                  return state::flapsIndex(a) != state::briefedTakeoffFlaps(a);
                              }),
                          act("Autobrake ... RTO", 2000,
                              [](const VariableReader&) { return controls::autobrake(autobrake::Rto); },
                              [](const VariableReader& a) { return state::autobrake(a) != autobrake::Rto; }),
                          verify("Recall ... Check", 2500),
                      }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::AfterStart); }});

    // line-up: on request of the pilot flying at the holding point
    flows.push_back({{flow::LineUp,
                      "Before takeoff",
                      {
                          act("Position lights ... STROBE & STEADY", 1500,
                              [](const VariableReader&) { return controls::positionLight(positionLight::StrobeAndSteady); },
                              [](const VariableReader& a) { return state::positionLight(a) != positionLight::StrobeAndSteady; }),
                          act("Landing lights ... ON", 1500, [](const VariableReader&) { return controls::landingLights(true); },
                              [](const VariableReader& a) { return !state::landingLightsOn(a); }),
                          act("Runway turnoff lights ... ON", 1500,
                              [](const VariableReader&) { return controls::runwayTurnoffLights(true); },
                              [](const VariableReader& a) { return !state::runwayTurnoffLightsOn(a); }),
                          act("Transponder ... TA/RA (SSR policy IVAO)", 2000,
                              [](const VariableReader&) { return controls::transponderTaRa(true); },
                              [](const VariableReader& a) { return state::ssrPolicyIvao(a); }),
                          announce("Cabin ... Notify", 1500, "paSeatsForTakeoff"),
                      }},
                     {}});

    // gear up after takeoff (also in a go-around climb): runway turnoff, taxi and wheel well lights off, whatever the
    // state of the flaps, the takeoff procedure and the checklists
    flows.push_back({{flow::GearUpLights,
                      "Gear up lights",
                      {
                          act("Runway turnoff lights ... OFF", 1500, [](const VariableReader&) { return controls::runwayTurnoffLights(false); },
                              [](const VariableReader& a) { return state::runwayTurnoffLightsOn(a); }),
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); },
                              [](const VariableReader& a) { return state::taxiLightOn(a); }),
                          act("Wheel well lights ... OFF", 1500,
                              [](const VariableReader&) { return controls::wheelWellLights(false); },
                              [](const VariableReader& a) { return state::wheelWellLightsOn(a); }),
                      }},
                     [](const SopContext& c) {
                         return state::airborne(c.aircraft) && !state::gearDown(c.aircraft) &&
                                (inPhase(c, FlightPhase::Takeoff) || inPhase(c, FlightPhase::AfterTakeoff) ||
                                 inPhase(c, FlightPhase::Climb) || inPhase(c, FlightPhase::GoAround));
                     }});

    // after takeoff: once the flaps are up
    flows.push_back({{flow::AfterTakeoff,
                      "After takeoff",
                      {
                          verify("Landing gear lever ... OFF", 2000),
                          act("Autobrake ... OFF", 2000,
                              [](const VariableReader&) { return controls::autobrake(autobrake::Off); },
                              [](const VariableReader& a) { return state::autobrake(a) != autobrake::Off; }),
                          verify("Engine start switches ... As needed", 2000),
                      }},
                     [](const SopContext& c) {
                         const auto* takeoff = c.crew.procedure(TAKEOFF_PROCEDURE_ID);
                         return inPhase(c, FlightPhase::AfterTakeoff) && takeoff != nullptr &&
                                takeoff->state() == domain::ProcedureState::Completed;
                     }});

    flows.push_back({{flow::ClimbTenThousand,
                      "Climb through 10000 ft",
                      {
                          act("Landing lights ... OFF", 2000, [](const VariableReader&) { return controls::landingLights(false); },
                              [](const VariableReader& a) { return state::landingLightsOn(a); }),
                          act("Wing lights ... OFF", 1500, [](const VariableReader&) { return controls::wingLights(false); },
                              [](const VariableReader& a) { return state::wingLightsOn(a); }),
                      }},
                     [](const SopContext& c) {
                         const auto phase = c.crew.phase();
                         return state::airborne(c.aircraft) &&
                                (phase == FlightPhase::Takeoff || phase == FlightPhase::AfterTakeoff ||
                                 phase == FlightPhase::Climb || phase == FlightPhase::Cruise) &&
                                c.aircraft.read(var::IndicatedAltitude) > TEN_THOUSAND_FEET;
                     }});

    // descent preparation: once the approach is briefed, before the descent checklist
    flows.push_back({{flow::DescentPreparation,
                      "Descent preparation",
                      {
                          act("Autobrake ... Set", 2000,
                              [](const VariableReader& a) { return controls::autobrake(state::briefedLandingAutobrake(a)); },
                              [](const VariableReader& a) {
                                  return state::autobrake(a) != state::briefedLandingAutobrake(a);
                              }),
                      }},
                     [](const SopContext& c) {
                         const auto phase = c.crew.phase();
                         return c.crew.isBriefingDone(domain::BriefingKind::Approach) &&
                                (phase == FlightPhase::Cruise || phase == FlightPhase::DescentPreparation ||
                                 phase == FlightPhase::Descent || phase == FlightPhase::Approach);
                     }});

    flows.push_back({{flow::DescentTenThousand,
                      "Descent through 10000 ft",
                      {
                          act("Landing lights ... ON", 2000, [](const VariableReader&) { return controls::landingLights(true); },
                              [](const VariableReader& a) { return !state::landingLightsOn(a); }),
                          act("Wing lights ... ON (night)", 1500, [](const VariableReader&) { return controls::wingLights(true); },
                              [](const VariableReader& a) { return state::night(a) && !state::wingLightsOn(a); }),
                          announce("Cabin ... Notify", 1500, "paSeatsForLanding"),
                      }},
                     [](const SopContext& c) {
                         const auto phase = c.crew.phase();
                         return (phase == FlightPhase::Descent || phase == FlightPhase::Approach) &&
                                c.aircraft.read(var::IndicatedAltitude) < TEN_THOUSAND_FEET;
                     }});

    // gear down on the approach (also a new approach after a go-around): runway turnoff and taxi lights on, wheel well
    // lights at night
    flows.push_back({{flow::GearDownLights,
                      "Gear down lights",
                      {
                          act("Runway turnoff lights ... ON", 1500, [](const VariableReader&) { return controls::runwayTurnoffLights(true); },
                              [](const VariableReader& a) { return !state::runwayTurnoffLightsOn(a); }),
                          act("Taxi light ... ON", 1500, [](const VariableReader&) { return controls::taxiLight(true); },
                              [](const VariableReader& a) { return !state::taxiLightOn(a); }),
                          act("Wheel well lights ... ON (night)", 1500,
                              [](const VariableReader&) { return controls::wheelWellLights(true); },
                              [](const VariableReader& a) { return state::night(a) && !state::wheelWellLightsOn(a); }),
                      }},
                     [](const SopContext& c) {
                         const auto phase = c.crew.phase();
                         return state::airborne(c.aircraft) && state::gearDown(c.aircraft) &&
                                (phase == FlightPhase::Descent || phase == FlightPhase::Approach);
                     }});

    Flow afterLanding{flow::AfterLanding,
                      "After landing",
                      {
                          act("Position lights ... STEADY", 1500,
                              [](const VariableReader&) { return controls::positionLight(positionLight::Steady); },
                              [](const VariableReader& a) { return state::positionLight(a) != positionLight::Steady; }),
                          act("Landing lights ... OFF", 1500, [](const VariableReader&) { return controls::landingLights(false); },
                              [](const VariableReader& a) { return state::landingLightsOn(a); }),
                          act("Taxi light ... ON", 1500, [](const VariableReader&) { return controls::taxiLight(true); },
                              [](const VariableReader& a) { return !state::taxiLightOn(a); }),
                          act("Probe heat ... OFF", 2000, [](const VariableReader&) { return controls::probeHeat(false); },
                              [](const VariableReader& a) { return !state::probeHeatOff(a); }),
                          act("Wing lights ... OFF", 1500, [](const VariableReader&) { return controls::wingLights(false); },
                              [](const VariableReader& a) { return state::wingLightsOn(a); }),
                      }};
    append(afterLanding.items, startApu());
    append(afterLanding.items, {
                          act("Engine start switches ... OFF", 2000,
                              [](const VariableReader&) { return controls::engineStartSwitches(ignition::Off); },
                              [](const VariableReader& a) { return !state::engineStartSwitchesAt(a, ignition::Off); }),
                          act("Flaps ... UP", 2500, [](const VariableReader&) { return controls::flaps(flaps::Up); }),
                          act("Autobrake ... OFF", 2000,
                              [](const VariableReader&) { return controls::autobrake(autobrake::Off); },
                              [](const VariableReader& a) { return state::autobrake(a) != autobrake::Off; }),
                          act("Transponder ... STBY (SSR policy IVAO)", 2000,
                              [](const VariableReader&) { return controls::transponderTaRa(false); },
                              [](const VariableReader& a) { return state::ssrPolicyIvao(a); }),
                          verify("Weather radar ... OFF", 1500),
                      });
    flows.push_back({std::move(afterLanding), [](const SopContext& c) { return inPhase(c, FlightPhase::AfterLanding); }});

    // taxi lights off: on request of the pilot flying after the after landing flow
    flows.push_back({{flow::TaxiLightsOff,
                      "Taxi lights off",
                      {
                          act("Runway turnoff lights ... OFF", 1500, [](const VariableReader&) { return controls::runwayTurnoffLights(false); },
                              [](const VariableReader& a) { return !state::switchesOff(a, {var::RunwayTurnoffLeft, var::RunwayTurnoffRight}); }),
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); },
                              [](const VariableReader& a) { return !state::switchesOff(a, {var::TaxiLight}); }),
                      }},
                     {}});

    flows.push_back({{flow::Shutdown,
                      "Shutdown",
                      {
                          act("Runway turnoff lights ... OFF", 1500, [](const VariableReader&) { return controls::runwayTurnoffLights(false); },
                              [](const VariableReader& a) { return state::runwayTurnoffLightsOn(a); }),
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); },
                              [](const VariableReader& a) { return state::taxiLightOn(a); }),
                          act("Wheel well lights ... OFF", 1500,
                              [](const VariableReader&) { return controls::wheelWellLights(false); },
                              [](const VariableReader& a) { return state::wheelWellLightsOn(a); }),
                          act("Transponder ... STBY (SSR policy VATSIM)", 2000,
                              [](const VariableReader&) { return controls::transponderTaRa(false); },
                              [](const VariableReader& a) { return !state::ssrPolicyIvao(a); }),
                          act("Electric hydraulic pumps ... OFF", 2000,
                              [](const VariableReader&) { return controls::electricHydraulicPumps(false); },
                              [](const VariableReader& a) {
                                  return !state::switchesOff(a, {var::HydElectric1Pump, var::HydElectric2Pump});
                              }),
                          verify("Window heat ... As needed", 1500),
                          verify("Pack switches ... AUTO", 1500),
                          verify("APU bleed air switch ... ON", 1500),
                      }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::Parking) && state::enginesShutDown(c.aircraft);
                     }});

    // secure: after the shutdown checklist, before the secure checklist
    flows.push_back({{flow::Secure,
                      "Secure",
                      {
                          act("IRS mode selectors ... OFF", 2500, [](const VariableReader&) { return controls::irs(irs::Off); },
                              [](const VariableReader& a) { return !state::irsAt(a, irs::Off); }),
                          act("Emergency exit lights ... OFF", 1500,
                              [](const VariableReader&) { return controls::emergencyExitLights(exitLights::Off); },
                              [](const VariableReader& a) { return state::selector(a, var::EmergencyExitLights) != exitLights::Off; }),
                          act("Window heat ... OFF", 2000, [](const VariableReader&) { return controls::windowHeat(false); },
                              [](const VariableReader& a) { return !state::windowHeatOff(a); }),
                          verify("Pack switches ... OFF", 1500),
                      }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::Securing); }});

    return flows;
}

std::vector<domain::PreflightEvent> preflightSchedule() {
    return {
        {0, flow::PreliminaryPreflight},
        {4 * MINUTE_MS, flow::ExteriorInspectionOut},
        // the first officer is outside for the exterior inspection
        {12 * MINUTE_MS, flow::ExteriorInspectionBack},
        {13 * MINUTE_MS, flow::OverheadPreflight},
        {19 * MINUTE_MS, flow::ForwardPanelPreflight},
        {24 * MINUTE_MS, flow::PedestalPreflight},
    };
}

}  // namespace vc::b38m
