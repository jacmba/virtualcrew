#include "B38mFlows.h"

#include <algorithm>
#include <cmath>
#include <memory>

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
using domain::Gestures;
using domain::Seat;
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
/** Pause between the flight director of the first officer and the one of the captain, in ms */
constexpr int FLIGHT_DIRECTOR_PAUSE_MS = 1500;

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

void join(Gestures& gestures, Gestures more) {
    gestures.insert(gestures.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
}

/** A generator switch is pulsed to ON unless it is held at ON: the neutral position says nothing about its state */
Gestures generatorPulses(const VariableReader& a, std::initializer_list<std::string_view> generators) {
    Gestures gestures;
    for (const auto generator : generators) {
        if (a.read(generator) != generator::On) {
            join(gestures, controls::generatorOn(generator));
        }
    }
    return gestures;
}

bool generatorsPending(const VariableReader& a, std::initializer_list<std::string_view> generators) {
    return !generatorPulses(a, generators).empty();
}

/** Flight directors to ON or OFF, first officer then captain (the captain's after a pause), those not there yet */
Gestures flightDirectors(const VariableReader& a, bool on) {
    const int target = on ? fcc::On : fcc::Off;
    Gestures gestures;
    if (state::selector(a, var::FlightDirector2) != target) {
        join(gestures, controls::flightDirector(Seat::FirstOfficer, on));
    }
    if (state::selector(a, var::FlightDirector1) != target) {
        auto captain = controls::flightDirector(Seat::Captain, on);
        if (!gestures.empty()) {
            captain.front().pauseBeforeMs = FLIGHT_DIRECTOR_PAUSE_MS;
        }
        join(gestures, std::move(captain));
    }
    return gestures;
}

bool flightDirectorsPending(const VariableReader& a, bool on) {
    return !flightDirectors(a, on).empty();
}

bool allVorAdfAt(const VariableReader& a, int position) {
    for (const auto pointer : {var::VorAdf1FirstOfficer, var::VorAdf2FirstOfficer, var::VorAdf1Captain,
                               var::VorAdf2Captain}) {
        if (state::selector(a, pointer) != position) {
            return false;
        }
    }
    return true;
}

bool firstOfficerPointersAt(const VariableReader& a, int position) {
    return state::selector(a, var::VorAdf1FirstOfficer) == position &&
           state::selector(a, var::VorAdf2FirstOfficer) == position;
}

bool centerPumpsOn(const VariableReader& a) {
    // not confirmed OFF: an unknown reading is not an off pump
    return !state::switchesOff(a, {var::FuelPumpCenterLeft, var::FuelPumpCenterRight});
}

/**
 * The APU can supply the aircraft: its switch is ON (or START), it runs (speed above 95 %, whatever the reading of the
 * switch), or the after landing flow, which starts it, is done and the switch is not confirmed OFF
 */
bool apuAvailable(const SopContext& c) {
    const auto& a = c.aircraft;
    return state::apuOn(a) || state::apuRunning(a) ||
           (c.crew.isFlowDone(flow::AfterLanding) && state::selector(a, var::ApuSwitch) != apu::Off);
}

bool inFlight(const VariableReader& a) {
    return a.read(var::OnGround) == 0.0;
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

/** LNAV: a short press of the push button (skipped when it already reads 1) */
std::vector<FlowItem> engageLnav() {
    return {act("LNAV ... ON", 1500, [](const VariableReader&) { return controls::pushButton(var::Lnav); },
                [](const VariableReader& a) { return a.read(var::Lnav) != 1.0; })};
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
                // night: the lights of the walkaround, on before the exterior inspection
                act("Logo light ... ON (night)", 1500, [](const VariableReader&) { return controls::logoLight(true); },
                    [](const VariableReader& a) { return state::night(a) && !state::switchesOn(a, {var::LogoLight}); }),
                act("Wing lights ... ON (night, exterior inspection)", 1500,
                    [](const VariableReader&) { return controls::wingLights(true); },
                    [](const VariableReader& a) { return state::night(a) && !state::wingLightsOn(a); }),
                act("Wheel well lights ... ON (night, exterior inspection)", 1500,
                    [](const VariableReader&) { return controls::wheelWellLights(true); },
                    [](const VariableReader& a) { return state::night(a) && !state::wheelWellLightsOn(a); }),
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
                act("Yaw damper ... ON", 3000, [](const VariableReader&) { return controls::yawDamper(true); },
                    [](const VariableReader& a) { return !state::switchesOn(a, {var::YawDamper}); }),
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
                act("Passenger signs: no smoking ... AUTO", 2000,
                    [](const VariableReader&) { return controls::passengerSign(var::NoSmoking, passengerSign::Auto); },
                    [](const VariableReader& a) { return state::selector(a, var::NoSmoking) != passengerSign::Auto; }),
                act("Passenger signs: fasten belts ... OFF", 2000,
                    [](const VariableReader&) { return controls::passengerSign(var::FastenBelts, passengerSign::Off); },
                    [](const VariableReader& a) { return state::selector(a, var::FastenBelts) != passengerSign::Off; }),
                act("Air conditioning panel: pack switches ... AUTO", 2000,
                    [](const VariableReader&) { return controls::packs(pack::Auto); },
                    [](const VariableReader& a) { return !state::packsAt(a, pack::Auto); }),
                act("Air conditioning panel: recirculation fans ... ON", 2000,
                    [](const VariableReader&) { return controls::recircFans(true); },
                    [](const VariableReader& a) { return !state::switchesOn(a, {var::RecircFan1, var::RecircFan2}); }),
                act("Air conditioning panel: isolation valve ... AUTO", 2000,
                    [](const VariableReader&) { return controls::isolationValve(isolationValve::Auto); },
                    [](const VariableReader& a) { return state::selector(a, var::IsolationValve) != isolationValve::Auto; }),
                act("Air conditioning panel: engine bleed air switches ... ON", 2000,
                    [](const VariableReader&) { return controls::engineBleeds(true); },
                    [](const VariableReader& a) { return !state::switchesOn(a, {var::EngineBleed1, var::EngineBleed2}); }),
                act("Air conditioning panel: APU bleed air switch ... ON", 2000,
                    [](const VariableReader&) { return controls::apuBleed(true); },
                    [](const VariableReader& a) { return !state::switchesOn(a, {var::ApuBleed}); }),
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
                act("EFIS control panel: minimums ... RST", 2000,
                    [](const VariableReader&) { return controls::minimumsReset(); }),
                act("EFIS control panel: VOR/ADF pointers ... VOR", 2500,
                    [](const VariableReader&) { return controls::vorAdfPointers(Seat::FirstOfficer, vorAdf::Vor); },
                    [](const VariableReader& a) { return !firstOfficerPointersAt(a, vorAdf::Vor); }),
                act("Mode control panel: course ... Captain's course", 2000,
                    [](const VariableReader& a) {
                        return controls::firstOfficerCourse(static_cast<int>(std::lround(a.read(var::Course1))));
                    },
                    [](const VariableReader& a) {
                        const double captain = a.read(var::Course1);
                        return !std::isnan(captain) && std::lround(captain) != std::lround(a.read(var::Course2));
                    }),
                act("Mode control panel: flight directors ... ON", 4000,
                    [](const VariableReader& a) { return flightDirectors(a, true); },
                    [](const VariableReader& a) { return flightDirectorsPending(a, true); }),
                verify("Flight instruments ... Check", 3000),
                verify("Landing gear panel ... Check", 2000),
                verify("Ground proximity panel ... Check", 2000),
            }};
    // MCP and altimeters, if the takeoff briefing has already been performed
    result.items.insert(result.items.begin() + 7, {setMcpAltitude(), setHeadingBug(), setAltimeters()});
    // master lights TEST held, then BRT
    auto lights = holdTest("Master lights ... TEST", var::MasterLights, test::LightsTest, test::LightsBright);
    result.items.insert(result.items.begin(), std::make_move_iterator(lights.begin()),
                        std::make_move_iterator(lights.end()));
    return result;
}

/** Weather radar OFF: the switch has only TEST (taken as OFF) and NORM (ON), two stable positions */
FlowItem weatherRadarOff() {
    return act("Weather radar ... OFF (TEST)", 2000,
               [](const VariableReader&) { return controls::weatherRadar(weatherRadar::Test); },
               [](const VariableReader& a) { return state::selector(a, var::WeatherRadarTest) != weatherRadar::Test; });
}

Flow pedestalPreflight() {
    Flow result{flow::PedestalPreflight,
            "First officer preflight: pedestal",
            {
                verify("Radio tuning panels ... Set", 3000),
                verify("Audio control panel ... Set", 2000),
                act("Transponder panel ... STBY, TCAS N, XPNDR", 2500,
                    [](const VariableReader&) { return controls::transponderPreflight(); }),
                verify("FMC CDU ... Check and crosscheck", 6000),
            }};
    // the weather radar switch has only TEST and NORM: TEST is OFF
    result.items.insert(result.items.begin(), weatherRadarOff());
    return result;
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
                          act("Center fuel pumps ... ON (center tank above 453 kg)", 2000,
                              [](const VariableReader&) { return controls::centerFuelPumps(true); },
                              [](const VariableReader& a) {
                                  return state::centerFuelAvailable(a) &&
                                         !state::switchesOn(a, {var::FuelPumpCenterLeft, var::FuelPumpCenterRight});
                              }),
                          act("Wing tank fuel pumps ... ON", 3000,
                              [](const VariableReader&) { return controls::wingFuelPumps(true); },
                              [](const VariableReader& a) {
                                  return !state::switchesOn(a, {var::FuelPumpForward1, var::FuelPumpAft1,
                                                                var::FuelPumpForward2, var::FuelPumpAft2});
                              }),
                          setPressurization(),
                          setMcpAltitude(),
                          setHeadingBug(),
                          setAltimeters(),
                          act("Transponder ... ON (SSR policy VATSIM)", 2500,
                              [](const VariableReader&) { return controls::transponderOn(); },
                              [](const VariableReader& a) { return !state::ssrPolicyIvao(a) && !state::transponderOn(a); }),
                      }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::BeforeStart) && c.crew.isChecklistDone(checklist::BeforeStart) &&
                                c.aircraft.isOn(var::BeaconLight);
                     }});

    // before taxi: once both engines are started
    flows.push_back({{flow::BeforeTaxi,
                      "Before taxi",
                      {
                          act("Generators 1 and 2 ... ON", 3000,
                              [](const VariableReader& a) { return generatorPulses(a, {var::Generator1, var::Generator2}); },
                              [](const VariableReader& a) { return generatorsPending(a, {var::Generator1, var::Generator2}); }),
                          act("Probe heat ... ON", 2000, [](const VariableReader&) { return controls::probeHeat(true); },
                              [](const VariableReader& a) { return !state::probeHeatOn(a); }),
                          act("Engine start switches ... CONT", 2000,
                              [](const VariableReader&) { return controls::engineStartSwitches(ignition::Continuous); },
                              [](const VariableReader& a) { return !state::engineStartSwitchesAt(a, ignition::Continuous); }),
                          act("Wing and engine anti-ice ... As briefed", 2000,
                              [](const VariableReader& a) { return controls::antiIce(state::briefedAntiIce(a)); },
                              [](const VariableReader& a) { return state::antiIce(a) != state::briefedAntiIce(a); }),
                          act("Pack switches ... AUTO", 2000, [](const VariableReader&) { return controls::packs(pack::Auto); },
                              [](const VariableReader& a) { return !state::packsAt(a, pack::Auto); }),
                          act("Isolation valve switch ... AUTO", 2000,
                              [](const VariableReader&) { return controls::isolationValve(isolationValve::Auto); },
                              [](const VariableReader& a) { return state::selector(a, var::IsolationValve) != isolationValve::Auto; }),
                          act("APU bleed air switch ... OFF", 2000, [](const VariableReader&) { return controls::apuBleed(false); },
                              [](const VariableReader& a) { return !state::switchesOff(a, {var::ApuBleed}); }),
                          act("APU switch ... OFF", 2000, [](const VariableReader&) { return controls::apuOff(); },
                              [](const VariableReader& a) { return state::selector(a, var::ApuSwitch) != apu::Off; }),
                          act("Flaps ... Set takeoff flaps", 3000,
                              [](const VariableReader& a) { return controls::flaps(state::briefedTakeoffFlaps(a)); },
                              [](const VariableReader& a) {
                                  return state::flapsIndex(a) != state::briefedTakeoffFlaps(a);
                              }),
                          act("Autobrake ... RTO", 2000,
                              [](const VariableReader&) { return controls::autobrake(autobrake::Rto); },
                              [](const VariableReader& a) { return state::autobrake(a) != autobrake::Rto; }),
                          act("Recall ... Push", 2000, [](const VariableReader&) { return controls::recall(); }),
                      }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::AfterStart); }});

    // taxi lights: on request of the pilot flying ("Clear on the left"), the first officer answers "Clear on the right"
    flows.push_back({{flow::TaxiLights,
                      "Taxi lights",
                      {
                          announce("Clear on the right", 1000, "clearRight"),
                          act("Runway turnoff lights ... ON", 1500,
                              [](const VariableReader&) { return controls::runwayTurnoffLights(true); },
                              [](const VariableReader& a) { return !state::runwayTurnoffLightsOn(a); }),
                          act("Taxi light ... ON", 1500, [](const VariableReader&) { return controls::taxiLight(true); },
                              [](const VariableReader& a) { return !state::taxiLightOn(a); }),
                      }},
                     {}});

    // line-up: on request of the pilot flying at the holding point
    flows.push_back({{flow::LineUp,
                      "Before takeoff",
                      {
                          act("Position lights ... STROBE & STEADY", 1500,
                              [](const VariableReader&) { return controls::positionLight(positionLight::StrobeAndSteady); },
                              [](const VariableReader& a) { return state::positionLight(a) != positionLight::StrobeAndSteady; }),
                          // the landing lights come on with the "Takeoff" announcement (takeoff procedure)
                          act("Runway turnoff lights ... ON", 1500,
                              [](const VariableReader&) { return controls::runwayTurnoffLights(true); },
                              [](const VariableReader& a) { return !state::runwayTurnoffLightsOn(a); }),
                          act("Weather radar ... ON (NORM)", 1500,
                              [](const VariableReader&) { return controls::weatherRadar(weatherRadar::Norm); },
                              [](const VariableReader& a) { return state::selector(a, var::WeatherRadarTest) != weatherRadar::Norm; }),
                          act("Pack switches ... OFF (as briefed)", 2500, [](const VariableReader&) { return controls::packs(pack::Off); },
                              [](const VariableReader& a) {
                                  return state::briefedTakeoffPacks(a) == takeoffPacks::Off && !state::packsAt(a, pack::Off);
                              }),
                          act("Autothrottle ... ARM", 1500, [](const VariableReader&) { return controls::autothrottle(true); },
                              [](const VariableReader& a) { return state::selector(a, var::Autothrottle) != fcc::On; }),
                          act("Transponder ... ON (SSR policy IVAO)", 2000,
                              [](const VariableReader&) { return controls::transponderOn(); },
                              [](const VariableReader& a) { return state::ssrPolicyIvao(a) && !state::transponderOn(a); }),
                          // the TCAS, whatever the SSR policy
                          act("TCAS ... TA/RA", 2000, [](const VariableReader&) { return controls::tcas(true); },
                              [](const VariableReader& a) { return !state::tcasTaRa(a); }),
                          // the chime signal to the cabin, then the announcement
                          // the fasten belts ON for the takeoff if they are not (the old chime left them ON), then the chime
                          act("Fasten belts ... ON", 1500,
                              [](const VariableReader&) {
                                  return controls::passengerSign(var::FastenBelts, passengerSign::On);
                              },
                              [](const VariableReader& a) {
                                  return state::selector(a, var::FastenBelts) != passengerSign::On;
                              }),
                          act("ATTEND ... Push (chime)", 2000,
                              [](const VariableReader&) { return controls::cabinChime(); }),
                          announce("Cabin ... Notify", 1500, "paSeatsForTakeoff"),
                      }},
                     {}});
    // LNAV after the autothrottle, before the transponder
    for (auto& definition : flows) {
        if (definition.flow.id == flow::LineUp) {
            auto lnav = engageLnav();
            auto& items = definition.flow.items;
            auto position = std::find_if(items.begin(), items.end(),
                                         [](const FlowItem& i) { return i.item.starts_with("Transponder"); });
            items.insert(position, std::make_move_iterator(lnav.begin()), std::make_move_iterator(lnav.end()));
        }
    }

    // gear up after takeoff (also in a go-around climb): runway turnoff, taxi and wheel well lights off, whatever the
    // state of the flaps, the takeoff procedure and the checklists
    flows.push_back({{flow::GearUpLights,
                      "Gear up lights",
                      {
                          act("Runway turnoff lights ... OFF", 1500, [](const VariableReader&) { return controls::runwayTurnoffLights(false); },
                              [](const VariableReader& a) { return !state::runwayTurnoffLightsOff(a); }),
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); },
                              [](const VariableReader& a) { return !state::taxiLightOff(a); }),
                          act("Wheel well lights ... OFF", 1500,
                              [](const VariableReader&) { return controls::wheelWellLights(false); },
                              [](const VariableReader& a) { return !state::wheelWellLightsOff(a); }),
                      }},
                     [](const SopContext& c) {
                         return state::airborne(c.aircraft) && !state::gearDown(c.aircraft) &&
                                (inPhase(c, FlightPhase::Takeoff) || inPhase(c, FlightPhase::AfterTakeoff) ||
                                 inPhase(c, FlightPhase::Climb) || inPhase(c, FlightPhase::GoAround));
                     }});

    // packs OFF for the takeoff: back to AUTO once the gear is up and its lights are done, left then right, then "packs on"
    {
        auto rightPack = act("Right pack switch ... AUTO", 1000, [](const VariableReader&) { return controls::rightPack(pack::Auto); },
                             [](const VariableReader& a) { return state::selector(a, var::RightPack) != pack::Auto; });
        rightPack.speech = {Utterance::pm("packsOn")};
        flows.push_back({{flow::PacksOn,
                          "Packs on",
                          {
                              // a second to wait before the right pack (its duration)
                              act("Left pack switch ... AUTO", 1000, [](const VariableReader&) { return controls::leftPack(pack::Auto); },
                                  [](const VariableReader& a) { return state::selector(a, var::LeftPack) != pack::Auto; }),
                              std::move(rightPack),
                          }},
                         [](const SopContext& c) {
                             const auto phase = c.crew.phase();
                             return state::airborne(c.aircraft) && !state::gearDown(c.aircraft) &&
                                    c.crew.isFlowDone(flow::GearUpLights) &&
                                    (phase == FlightPhase::Takeoff || phase == FlightPhase::AfterTakeoff ||
                                     phase == FlightPhase::Climb || phase == FlightPhase::GoAround) &&
                                    state::briefedTakeoffPacks(c.aircraft) == takeoffPacks::Off &&
                                    !state::packsAt(c.aircraft, pack::Auto);
                         }});
    }

    // the center tank is empty in flight: its pumps are switched off (never on the ground)
    flows.push_back({{flow::CenterFuelPumpsOff,
                      "Center fuel pumps off",
                      {
                          act("Center fuel pumps ... OFF (center tank empty)", 2500,
                              [](const VariableReader&) { return controls::centerFuelPumps(false); },
                              [](const VariableReader& a) { return centerPumpsOn(a); }),
                      }},
                     [](const SopContext& c) {
                         return inFlight(c.aircraft) && state::centerFuelEmpty(c.aircraft) && centerPumpsOn(c.aircraft);
                     }});

    // after takeoff: once the flaps are up
    flows.push_back({{flow::AfterTakeoff,
                      "After takeoff",
                      {
                          act("Autobrake ... OFF", 2000,
                              [](const VariableReader&) { return controls::autobrake(autobrake::Off); },
                              [](const VariableReader& a) { return state::autobrake(a) != autobrake::Off; }),
                          // continuous ignition is kept with the engine anti-ice on
                          act("Engine start switches ... OFF (unless engine anti-ice ON)", 2000,
                              [](const VariableReader&) { return controls::engineStartSwitches(ignition::Off); },
                              [](const VariableReader& a) {
                                  return state::antiIce(a) == antiIce::Off && !state::engineStartSwitchesAt(a, ignition::Off);
                              }),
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
                              [](const VariableReader& a) { return !state::landingLightsOff(a); }),
                          act("Wing lights ... OFF", 1500, [](const VariableReader&) { return controls::wingLights(false); },
                              [](const VariableReader& a) { return !state::wingLightsOff(a); }),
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
                          act("Fasten belts ... ON", 1500,
                              [](const VariableReader&) { return controls::passengerSign(var::FastenBelts, passengerSign::On); },
                              [](const VariableReader& a) { return state::selector(a, var::FastenBelts) != passengerSign::On; }),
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

    // final approach: the continuous ignition with the gear down (also a new approach after a go-around)
    flows.push_back({{flow::FinalApproach,
                      "Final approach",
                      {
                          act("Engine start switches ... CONT", 2000,
                              [](const VariableReader&) { return controls::engineStartSwitches(ignition::Continuous); },
                              [](const VariableReader& a) { return !state::engineStartSwitchesAt(a, ignition::Continuous); }),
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
                              [](const VariableReader& a) { return !state::landingLightsOff(a); }),
                          act("Taxi light ... ON", 1500, [](const VariableReader&) { return controls::taxiLight(true); },
                              [](const VariableReader& a) { return !state::taxiLightOn(a); }),
                          act("Probe heat ... OFF", 2000, [](const VariableReader&) { return controls::probeHeat(false); },
                              [](const VariableReader& a) { return !state::probeHeatOff(a); }),
                          act("Wing lights ... OFF", 1500, [](const VariableReader&) { return controls::wingLights(false); },
                              [](const VariableReader& a) { return !state::wingLightsOff(a); }),
                          weatherRadarOff(),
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
                          // the TCAS, whatever the SSR policy
                          act("TCAS ... STBY (XPNDR)", 2000, [](const VariableReader&) { return controls::tcas(false); },
                              [](const VariableReader& a) { return state::tcasActive(a); }),
                          act("Transponder ... STBY (SSR policy IVAO)", 2000,
                              [](const VariableReader&) { return controls::transponderStandby(); },
                              [](const VariableReader& a) { return state::ssrPolicyIvao(a); }),
                          // first officer then captain
                          act("Flight directors ... OFF", 3000,
                              [](const VariableReader& a) { return flightDirectors(a, false); },
                              [](const VariableReader& a) { return flightDirectorsPending(a, false); }),
                          act("Autothrottle ... OFF", 1500, [](const VariableReader&) { return controls::autothrottle(false); },
                              [](const VariableReader& a) { return state::selector(a, var::Autothrottle) != fcc::Off; }),
                          act("VOR/ADF pointers ... OFF", 4000,
                              [](const VariableReader&) {
                                  auto gestures = controls::vorAdfPointers(Seat::FirstOfficer, vorAdf::Off);
                                  join(gestures, controls::vorAdfPointers(Seat::Captain, vorAdf::Off));
                                  return gestures;
                              },
                              [](const VariableReader& a) { return !allVorAdfAt(a, vorAdf::Off); }),
                      });
    flows.push_back({std::move(afterLanding), [](const SopContext& c) { return inPhase(c, FlightPhase::AfterLanding); }});

    // parking brake set with the engines running: APU generators and bleed on, engine bleeds off. It waits for the taxi
    // lights flow when the pilot flying asked for it (the brake alone is enough otherwise) and for the APU
    flows.push_back({{flow::ParkingArrival,
                      "Parking arrival",
                      {
                          act("APU generators 1 and 2 ... ON", 3000,
                              [](const VariableReader& a) {
                                  return generatorPulses(a, {var::ApuGenerator1, var::ApuGenerator2});
                              },
                              [](const VariableReader& a) {
                                  return generatorsPending(a, {var::ApuGenerator1, var::ApuGenerator2});
                              }),
                          act("APU bleed air switch ... ON", 1500, [](const VariableReader&) { return controls::apuBleed(true); },
                              [](const VariableReader& a) { return !state::switchesOn(a, {var::ApuBleed}); }),
                          act("Engine bleed air switches 1 and 2 ... OFF", 2500,
                              [](const VariableReader&) { return controls::engineBleeds(false); },
                              [](const VariableReader& a) { return !state::switchesOff(a, {var::EngineBleed1, var::EngineBleed2}); }),
                      }},
                     [](const SopContext& c) {
                         const bool lightsRequested = c.crew.isFlowStarted(flow::TaxiLightsOff);
                         return inPhase(c, FlightPhase::Parking) && !state::enginesShutDown(c.aircraft) &&
                                apuAvailable(c) &&
                                (!lightsRequested || c.crew.isFlowDone(flow::TaxiLightsOff));
                     }});

    // taxi lights off: on request of the pilot flying after the after landing flow
    flows.push_back({{flow::TaxiLightsOff,
                      "Taxi lights off",
                      {
                          act("Runway turnoff lights ... OFF", 1500, [](const VariableReader&) { return controls::runwayTurnoffLights(false); },
                              [](const VariableReader& a) { return !state::runwayTurnoffLightsOff(a); }),
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); },
                              [](const VariableReader& a) { return !state::taxiLightOff(a); }),
                      }},
                     {}});

    flows.push_back({{flow::Shutdown,
                      "Shutdown",
                      {
                          act("Runway turnoff lights ... OFF", 1500, [](const VariableReader&) { return controls::runwayTurnoffLights(false); },
                              [](const VariableReader& a) { return !state::runwayTurnoffLightsOff(a); }),
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); },
                              [](const VariableReader& a) { return !state::taxiLightOff(a); }),
                          act("Wheel well lights ... OFF", 1500,
                              [](const VariableReader&) { return controls::wheelWellLights(false); },
                              [](const VariableReader& a) { return !state::wheelWellLightsOff(a); }),
                          act("Transponder ... STBY (SSR policy VATSIM)", 2000,
                              [](const VariableReader&) { return controls::transponderStandby(); },
                              [](const VariableReader& a) { return !state::ssrPolicyIvao(a); }),
                          act("Electric hydraulic pumps ... OFF", 2000,
                              [](const VariableReader&) { return controls::electricHydraulicPumps(false); },
                              [](const VariableReader& a) {
                                  return !state::switchesOff(a, {var::HydElectric1Pump, var::HydElectric2Pump});
                              }),
                          act("Fuel pumps ... OFF", 4000,
                              [](const VariableReader& a) {
                                  // the wing tank pumps, then the center ones, those still on
                                  Gestures gestures;
                                  for (const auto pump : {var::FuelPumpForward1, var::FuelPumpAft1, var::FuelPumpForward2,
                                                          var::FuelPumpAft2, var::FuelPumpCenterLeft,
                                                          var::FuelPumpCenterRight}) {
                                      if (a.read(pump) != 1.0) {
                                          join(gestures, controls::switches({pump}, false));
                                      }
                                  }
                                  return gestures;
                              },
                              [](const VariableReader& a) {
                                  return !state::switchesOff(a, {var::FuelPumpForward1, var::FuelPumpAft1, var::FuelPumpForward2,
                                                                 var::FuelPumpAft2, var::FuelPumpCenterLeft,
                                                                 var::FuelPumpCenterRight});
                              }),
                          act("Fasten belts ... OFF", 1500,
                              [](const VariableReader&) { return controls::passengerSign(var::FastenBelts, passengerSign::Off); },
                              [](const VariableReader& a) { return state::selector(a, var::FastenBelts) != passengerSign::Off; }),
                          verify("Window heat ... As needed", 1500),
                          act("Pack switches ... AUTO", 1500, [](const VariableReader&) { return controls::packs(pack::Auto); },
                              [](const VariableReader& a) { return !state::packsAt(a, pack::Auto); }),
                          act("APU bleed air switch ... ON", 1500, [](const VariableReader&) { return controls::apuBleed(true); },
                              [](const VariableReader& a) { return !state::switchesOn(a, {var::ApuBleed}); }),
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
                          act("Pack switches ... OFF", 2000, [](const VariableReader&) { return controls::packs(pack::Off); },
                              [](const VariableReader& a) { return !state::packsAt(a, pack::Off); }),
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
