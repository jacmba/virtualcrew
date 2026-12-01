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

FlowItem act(std::string item, int durationMs, std::function<CockpitActions(const VariableReader&)> actions,
             domain::Condition condition = {}) {
    return FlowItem{std::move(item), durationMs, std::move(condition), std::move(actions), {}};
}

FlowItem announce(std::string item, int durationMs, domain::PhraseId phrase) {
    return FlowItem{std::move(item), durationMs, {}, {}, {Utterance::pm(std::move(phrase))}};
}

bool inPhase(const SopContext& context, FlightPhase phase) {
    return context.crew.phase() == phase;
}

Flow preliminaryPreflight() {
    return {flow::PreliminaryPreflight,
            "Preliminary preflight",
            {
                verify("IRS mode selectors ... OFF, then NAV", 4000),
                verify("Battery switch ... Guard closed", 2500),
                verify("Electrical power ... Established", 3000),
                verify("Emergency exit lights ... Guard closed", 2500),
                verify("Fire tests (engines, APU, cargo) ... Perform", 8000),
                verify("Flight deck door ... Check", 2500),
                verify("Oxygen and emergency equipment ... Check", 5000),
            }};
}

Flow overheadPreflight() {
    return {flow::OverheadPreflight,
            "First officer preflight: overhead panel",
            {
                verify("Flight control panel ... Check", 4000),
                verify("Fuel panel ... Check", 3000),
                verify("Electrical panel ... Check", 3000),
                act("Probe heat ... OFF", 2000, [](const VariableReader&) { return controls::probeHeat(false); },
                    [](const VariableReader& a) { return a.isOn(var::ProbeHeat); }),
                verify("Window heat ... ON", 2000),
                verify("Wing and engine anti-ice ... OFF", 2000),
                verify("Hydraulic panel ... Set", 2500),
                verify("Air conditioning and pressurization panels ... Set", 4000),
                verify("Lighting panel ... Set", 2500),
                verify("Ignition select switch ... IGN L or R", 2000),
                verify("Engine start switches ... OFF", 2000),
            }};
}

Flow forwardPanelPreflight() {
    return {flow::ForwardPanelPreflight,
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
}

Flow pedestalPreflight() {
    return {flow::PedestalPreflight,
            "First officer preflight: pedestal",
            {
                verify("Weather radar ... Test, then OFF", 4000),
                verify("Radio tuning panels ... Set", 3000),
                verify("Audio control panel ... Set", 2000),
                act("Transponder ... STBY", 2500, [](const VariableReader&) { return controls::transponderTaRa(false); }),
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
                          act("Transponder ... TA/RA (SSR policy VATSIM)", 2500,
                              [](const VariableReader&) { return controls::transponderTaRa(true); },
                              [](const VariableReader& a) { return !state::ssrPolicyIvao(a); }),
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
                              [](const VariableReader& a) { return !a.isOn(var::ProbeHeat); }),
                          verify("Wing and engine anti-ice ... As needed", 2000),
                          verify("Pack switches ... AUTO", 2000),
                          verify("Isolation valve switch ... AUTO", 2000),
                          verify("APU bleed air switch ... OFF", 2000),
                          verify("APU switch ... OFF", 2000),
                          verify("Engine start switches ... CONT", 2000),
                          act("Flaps ... Set takeoff flaps", 3000,
                              [](const VariableReader& a) { return controls::flaps(state::briefedTakeoffFlaps(a)); },
                              [](const VariableReader& a) {
                                  return state::flapsIndex(a) != state::briefedTakeoffFlaps(a);
                              }),
                          verify("Autobrake ... RTO", 2000),
                          verify("Recall ... Check", 2500),
                      }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::AfterStart); }});

    // line-up: on request of the pilot flying at the holding point
    flows.push_back({{flow::LineUp,
                      "Before takeoff",
                      {
                          act("Strobe lights ... ON", 1500, [](const VariableReader&) { return controls::strobeLights(true); }),
                          act("Transponder ... TA/RA (SSR policy IVAO)", 2000,
                              [](const VariableReader&) { return controls::transponderTaRa(true); },
                              [](const VariableReader& a) { return state::ssrPolicyIvao(a); }),
                          act("Landing lights ... ON", 1500, [](const VariableReader&) { return controls::landingLights(true); }),
                          announce("Cabin ... Notify", 1500, "paSeatsForTakeoff"),
                      }},
                     {}});

    // after takeoff: once the flaps are up
    flows.push_back({{flow::AfterTakeoff,
                      "After takeoff",
                      {
                          verify("Landing gear lever ... OFF", 2000),
                          verify("Autobrake ... OFF", 2000),
                          verify("Engine start switches ... As needed", 2000),
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); }),
                      }},
                     [](const SopContext& c) {
                         const auto* takeoff = c.crew.procedure(TAKEOFF_PROCEDURE_ID);
                         return inPhase(c, FlightPhase::AfterTakeoff) && takeoff != nullptr &&
                                takeoff->state() == domain::ProcedureState::Completed;
                     }});

    flows.push_back({{flow::ClimbTenThousand,
                      "Climb through 10000 ft",
                      {act("Landing lights ... OFF", 2000, [](const VariableReader&) { return controls::landingLights(false); })}},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::Climb) &&
                                c.aircraft.read(var::IndicatedAltitude) > TEN_THOUSAND_FEET;
                     }});

    flows.push_back({{flow::DescentTenThousand,
                      "Descent through 10000 ft",
                      {
                          act("Landing lights ... ON", 2000, [](const VariableReader&) { return controls::landingLights(true); }),
                          announce("Cabin ... Notify", 1500, "paSeatsForLanding"),
                      }},
                     [](const SopContext& c) {
                         const auto phase = c.crew.phase();
                         return (phase == FlightPhase::Descent || phase == FlightPhase::Approach) &&
                                c.aircraft.read(var::IndicatedAltitude) < TEN_THOUSAND_FEET;
                     }});

    flows.push_back({{flow::AfterLanding,
                      "After landing",
                      {
                          act("Strobe lights ... OFF", 1500, [](const VariableReader&) { return controls::strobeLights(false); }),
                          act("Landing lights ... OFF", 1500, [](const VariableReader&) { return controls::landingLights(false); }),
                          act("Taxi light ... ON", 1500, [](const VariableReader&) { return controls::taxiLight(true); }),
                          act("Probe heat ... OFF", 2000, [](const VariableReader&) { return controls::probeHeat(false); }),
                          act("APU ... START", 2500, [](const VariableReader&) { return controls::apuStart(); }),
                          verify("Engine start switches ... OFF", 2000),
                          act("Flaps ... UP", 2500, [](const VariableReader&) { return controls::flaps(flaps::Up); }),
                          verify("Autobrake ... OFF", 2000),
                          act("Transponder ... STBY (SSR policy IVAO)", 2000,
                              [](const VariableReader&) { return controls::transponderTaRa(false); },
                              [](const VariableReader& a) { return state::ssrPolicyIvao(a); }),
                          verify("Weather radar ... OFF", 1500),
                      }},
                     [](const SopContext& c) { return inPhase(c, FlightPhase::AfterLanding); }});

    flows.push_back({{flow::Shutdown,
                      "Shutdown",
                      {
                          act("Taxi light ... OFF", 1500, [](const VariableReader&) { return controls::taxiLight(false); }),
                          act("Transponder ... STBY (SSR policy VATSIM)", 2000,
                              [](const VariableReader&) { return controls::transponderTaRa(false); },
                              [](const VariableReader& a) { return !state::ssrPolicyIvao(a); }),
                          verify("Window heat ... As needed", 1500),
                          verify("Pack switches ... AUTO", 1500),
                          verify("APU bleed air switch ... ON", 1500),
                      }},
                     [](const SopContext& c) {
                         return inPhase(c, FlightPhase::Parking) && state::enginesShutDown(c.aircraft);
                     }});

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
