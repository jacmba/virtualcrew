#include "A32xSop.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "A32xCabinFacts.h"
#include "A32xControls.h"
#include "A32xLoadSheet.h"
#include "A32xVariables.h"
#include "application/crew/CabinMonitor.h"
#include "application/crew/DispatcherMonitor.h"
#include "briefing/A32xBriefing.h"
#include "checklists/A32xChecklists.h"
#include "checks/A32xBrakeCheck.h"
#include "checks/A32xFlightControlCheck.h"
#include "flows/A32xFlows.h"
#include "monitors/A32xMonitors.h"
#include "procedures/A32xProcedures.h"

namespace vc::a32x {

using domain::FlightPhase;
using domain::PrimaryAction;
using domain::ProcedureState;
using domain::SopContext;
using domain::VariableReader;

namespace {

constexpr double TAXI_SPEED = 3.0;
/** Ground speed from which the taxi starts for the brake check (the phase changes at TAXI_SPEED) */
constexpr double BRAKE_CHECK_SPEED = 2.0;
constexpr double TAKEOFF_ROLL_SPEED = 40.0;
constexpr double RUNWAY_EXIT_SPEED = 30.0;
/** Speed brake handle below this value: retracted (RET is 1, ARMED 0, deployed above 1) */
constexpr double SPEEDBRAKE_STOWED = 1.5;
constexpr double STOPPED_SPEED = 1.0;
constexpr double CRUISE_MIN_ALTITUDE = 10000.0;
constexpr double LEVEL_VS = 300.0;
constexpr double LEVEL_ALTITUDE_TOLERANCE = 200.0;
constexpr double CRUISE_FALLBACK_ALTITUDE = 18000.0;
constexpr double DESCENT_VS = -1000.0;
constexpr double APPROACH_ALTITUDE = 10000.0;
constexpr double APPROACH_VS = -300.0;
constexpr double LANDING_RADIO_ALTITUDE = 50.0;
constexpr double GO_AROUND_VS = 300.0;
/** "Continue" is accepted from this height above the minimums down, in feet (radio altitude) */
constexpr double MINIMUMS_MARGIN = 100.0;
/** Minimums when none is briefed, in feet */
constexpr double UNBRIEFED_MINIMUMS = 200.0;

const std::map<std::string, std::string> CHECKLIST_LABELS = {
    {checklist::CockpitPreparation, "COCKPIT PREPARATION checklist"},
    {checklist::BeforeStart, "BEFORE START checklist"},
    {checklist::AfterStart, "AFTER START checklist"},
    {checklist::Taxi, "TAXI checklist"},
    {checklist::LineUp, "LINE-UP checklist"},
    {checklist::Approach, "APPROACH checklist"},
    {checklist::Landing, "LANDING checklist"},
    {checklist::AfterLanding, "AFTER LANDING checklist"},
    {checklist::Parking, "PARKING checklist"},
    {checklist::Securing, "SECURING THE AIRCRAFT checklist"},
};

ProcedureState procedureState(const SopContext& context, const std::string& id) {
    const auto* runner = context.crew.procedure(id);
    return runner != nullptr ? runner->state() : ProcedureState::Completed;
}

FlightPhase phaseOf(const SopContext& context) {
    return context.crew.phase();
}

bool in(FlightPhase phase, std::initializer_list<FlightPhase> phases) {
    return std::find(phases.begin(), phases.end(), phase) != phases.end();
}

bool goingAround(const VariableReader& aircraft) {
    return state::airborne(aircraft) && state::takeoffThrust(aircraft) &&
           state::value(aircraft, var::VerticalSpeed) > GO_AROUND_VS;
}

bool atCruiseLevel(const VariableReader& aircraft, double altitude) {
    const double selected = state::value(aircraft, var::FcuAltitude);
    if (selected > 0.0 && std::abs(altitude - selected) < LEVEL_ALTITUDE_TOLERANCE) {
        return true;
    }
    return state::value(aircraft, var::PressureAltitude) >= CRUISE_FALLBACK_ALTITUDE;
}

std::optional<FlightPhase> fromGroundBeforeTakeoff(const SopContext& context) {
    const auto& aircraft = context.aircraft;
    const auto phase = phaseOf(context);
    if (state::onGround(aircraft) && state::takeoffThrust(aircraft) && state::ias(aircraft) > TAKEOFF_ROLL_SPEED) {
        return FlightPhase::Takeoff;
    }
    if (in(phase, {FlightPhase::Preflight, FlightPhase::BeforeStart}) && state::starting(aircraft)) {
        return FlightPhase::EngineStart;
    }
    if (in(phase, {FlightPhase::Preflight, FlightPhase::BeforeStart, FlightPhase::EngineStart,
                   FlightPhase::AfterStart}) &&
        state::onGround(aircraft) && !state::parkingBrakeSet(aircraft) && state::groundSpeed(aircraft) > TAXI_SPEED &&
        state::bothEnginesRunning(aircraft)) {
        return FlightPhase::Taxi;
    }
    return std::nullopt;
}

/** The nose light is at TAXI or T.O. and the runway turnoff lights are on */
bool taxiLightsOn(const VariableReader& aircraft) {
    return state::value(aircraft, var::NoseLight) >= position::NoseTaxi && state::switchedOn(aircraft, var::RunwayTurnoff);
}

/**
 * "Clear on the left" (taxi lights): offered once the after start flow, the AFTER START checklist and the flight control
 * check are done, while the aircraft is not taxiing (stopped or about to move) and until the TAXI checklist is done,
 * unless the nose and runway turnoff lights are on already. Offered once: asking for it, or switching the lights on
 * himself, ends the offer. The first officer never answers ("Clear on the right") nor switches the lights on before it.
 */
bool taxiLightsOffered(const SopContext& context) {
    const auto& crew = context.crew;
    const auto& aircraft = context.aircraft;
    return in(phaseOf(context), {FlightPhase::AfterStart, FlightPhase::Taxi}) && crew.isFlowDone(flow::AfterStart) &&
           crew.isChecklistDone(checklist::AfterStart) && crew.isCheckDone(FLIGHT_CONTROL_CHECK_ID) &&
           !crew.isChecklistDone(checklist::Taxi) && !crew.isFlowStarted(flow::TaxiLights) &&
           state::groundSpeed(aircraft) < TAXI_SPEED && !taxiLightsOn(aircraft);
}

/**
 * "Taxi lights off": during the taxi in there is no other way to ask for it. Offered once the AFTER LANDING checklist is
 * done, while the nose or runway turnoff lights are on; asking for it ends the offer.
 */
bool taxiLightsOffOffered(const SopContext& context) {
    const auto& crew = context.crew;
    const auto& aircraft = context.aircraft;
    return phaseOf(context) == FlightPhase::AfterLanding && crew.isChecklistDone(checklist::AfterLanding) &&
           !crew.isFlowStarted(flow::TaxiLightsOff) &&
           (state::value(aircraft, var::NoseLight) > position::Off || state::switchedOn(aircraft, var::RunwayTurnoff));
}

/**
 * The brake check: the taxi starts (parking brake released, ground speed above BRAKE_CHECK_SPEED) after the after start flow.
 * It is not offered during the pushback: the engines are started after it.
 */
bool brakeCheckOffered(const SopContext& context) {
    const auto& crew = context.crew;
    const auto& aircraft = context.aircraft;
    return in(phaseOf(context), {FlightPhase::AfterStart, FlightPhase::Taxi}) && crew.isFlowDone(flow::AfterStart) &&
           !crew.isCheckDone(BRAKE_CHECK_ID) && !state::parkingBrakeSet(aircraft) &&
           state::groundSpeed(aircraft) > BRAKE_CHECK_SPEED;
}

}  // namespace

std::optional<FlightPhase> A32xSop::nextPhase(const SopContext& context) const {
    const auto& aircraft = context.aircraft;
    const auto& crew = context.crew;
    const auto phase = phaseOf(context);

    if (in(phase, {FlightPhase::Preflight, FlightPhase::TakeoffBriefing, FlightPhase::BeforeStart,
                   FlightPhase::EngineStart, FlightPhase::AfterStart, FlightPhase::Taxi,
                   FlightPhase::BeforeTakeoff})) {
        if (const auto next = fromGroundBeforeTakeoff(context)) {
            return next;
        }
    }

    const double altitude = state::value(aircraft, var::IndicatedAltitude);
    const double vs = state::value(aircraft, var::VerticalSpeed);
    switch (phase) {
        case FlightPhase::Preflight:
            return crew.isPreflightComplete() ? std::optional(FlightPhase::BeforeStart) : std::nullopt;
        case FlightPhase::TakeoffBriefing: return FlightPhase::BeforeStart;
        case FlightPhase::EngineStart:
            // the user starts the engines (ENG MODE and masters); the flow goes on once both are running and stable
            return state::enginesStable(aircraft) && !state::starting(aircraft)
                       ? std::optional(FlightPhase::AfterStart)
                       : std::nullopt;
        case FlightPhase::Takeoff:
            if (procedureState(context, TAKEOFF_PROCEDURE_ID) == ProcedureState::Aborted &&
                state::groundSpeed(aircraft) < RUNWAY_EXIT_SPEED) {
                return FlightPhase::Taxi;  // rejected takeoff
            }
            return state::airborne(aircraft) && procedureState(context, TAKEOFF_PROCEDURE_ID) == ProcedureState::Completed
                       ? std::optional(FlightPhase::AfterTakeoff)
                       : std::nullopt;
        case FlightPhase::AfterTakeoff:
            // no checklist after the takeoff: the climb starts with the clean configuration (gear and flaps up)
            return crew.isFlowDone(flow::CleanConfiguration) ? std::optional(FlightPhase::Climb) : std::nullopt;
        case FlightPhase::Climb:
            if (altitude > CRUISE_MIN_ALTITUDE && std::abs(vs) < LEVEL_VS && atCruiseLevel(aircraft, altitude)) {
                return FlightPhase::Cruise;
            }
            if (crew.isBriefingDone(domain::BriefingKind::Approach) && altitude < APPROACH_ALTITUDE &&
                vs < APPROACH_VS) {
                return FlightPhase::Approach;
            }
            return std::nullopt;
        case FlightPhase::Cruise:
            if (crew.isBriefingDone(domain::BriefingKind::Approach)) {
                return FlightPhase::DescentPreparation;
            }
            return vs < DESCENT_VS ? std::optional(FlightPhase::Descent) : std::nullopt;
        case FlightPhase::DescentPreparation:
            return vs < DESCENT_VS ? std::optional(FlightPhase::Descent) : std::nullopt;
        case FlightPhase::Descent:
            return altitude < APPROACH_ALTITUDE && vs < APPROACH_VS ? std::optional(FlightPhase::Approach)
                                                                    : std::nullopt;
        case FlightPhase::Approach:
            if (goingAround(aircraft)) {
                return FlightPhase::GoAround;
            }
            if (state::onGround(aircraft) || state::value(aircraft, var::RadioAltitude) < LANDING_RADIO_ALTITUDE) {
                return FlightPhase::Landing;
            }
            return std::nullopt;
        case FlightPhase::GoAround:
            return procedureState(context, GO_AROUND_PROCEDURE_ID) == ProcedureState::Completed
                       ? std::optional(FlightPhase::Climb)
                       : std::nullopt;
        case FlightPhase::Landing:
            if (goingAround(aircraft)) {
                return FlightPhase::GoAround;
            }
            // the pilot flying disarms the ground spoilers once the runway is vacated: the cue of the after landing flow
            if (state::onGround(aircraft) && state::groundSpeed(aircraft) < RUNWAY_EXIT_SPEED &&
                !state::groundSpoilersArmed(aircraft) && state::value(aircraft, var::Speedbrake) < SPEEDBRAKE_STOWED) {
                return FlightPhase::AfterLanding;
            }
            return std::nullopt;
        case FlightPhase::AfterLanding:
            return state::parkingBrakeSet(aircraft) && state::groundSpeed(aircraft) < STOPPED_SPEED
                       ? std::optional(FlightPhase::Parking)
                       : std::nullopt;
        case FlightPhase::Parking:
            if (!crew.isChecklistDone(checklist::Parking)) {
                return std::nullopt;
            }
            // the aircraft is secured on the last flight of the day only
            return state::lastFlight(aircraft) ? FlightPhase::Securing : FlightPhase::Idle;
        case FlightPhase::Securing:
            return crew.isChecklistDone(checklist::Securing) ? std::optional(FlightPhase::Idle) : std::nullopt;
        default: return std::nullopt;
    }
}

domain::CrewOutput A32xSop::onPhaseChanged(FlightPhase from, FlightPhase to, const SopContext& context,
                                           domain::CrewControl& control) const {
    (void)context;
    const bool approachBefore = in(from, {FlightPhase::Descent, FlightPhase::Approach});
    if (in(to, {FlightPhase::Descent, FlightPhase::Approach}) && !approachBefore) {
        // a new approach, also after a go-around
        control.resetProcedure(APPROACH_PROCEDURE_ID);
    }
    if (to == FlightPhase::GoAround) {
        control.resetProcedure(GO_AROUND_PROCEDURE_ID);
        control.completeProcedure(APPROACH_PROCEDURE_ID);
        // the approach and landing checklists are read again for the next approach
        control.forgetChecklist(checklist::Approach);
        control.forgetChecklist(checklist::Landing);
        // the lights of the gear are changed again with the gear of the go-around and of the next approach
        control.forgetFlow(flow::GearUpLights);
        control.forgetFlow(flow::CleanConfiguration);
        control.forgetFlow(flow::GearDownConfiguration);
    }
    if (to == FlightPhase::Taxi && from == FlightPhase::Takeoff) {
        // after a rejected takeoff, the line-up and the takeoff are done again
        control.forgetFlow(flow::LineUp);
        control.forgetChecklist(checklist::LineUp);
        control.resetProcedure(TAKEOFF_PROCEDURE_ID);
    }
    return {};
}

std::vector<FlightPhase> A32xSop::phaseSequence() const {
    return {FlightPhase::Preflight, FlightPhase::BeforeStart,       FlightPhase::EngineStart,
            FlightPhase::AfterStart, FlightPhase::Taxi,             FlightPhase::BeforeTakeoff,
            FlightPhase::Takeoff,    FlightPhase::AfterTakeoff,     FlightPhase::Climb,
            FlightPhase::Cruise,     FlightPhase::DescentPreparation, FlightPhase::Descent,
            FlightPhase::Approach,   FlightPhase::Landing,          FlightPhase::AfterLanding,
            FlightPhase::Parking,    FlightPhase::Securing};
}

void A32xSop::onPhaseForced(FlightPhase from, FlightPhase to, const SopContext& context,
                            domain::CrewControl& control) const {
    (void)context;
    const bool forward = to > from;

    // What the crew does, by the phase it belongs to: done when the phase is before the new one (forward), forgotten
    // when it is the new phase or a later one (backward)
    enum class Kind { Checklist, Flow, Check };
    struct Item {
        FlightPhase phase;
        Kind kind;
        const std::string& id;
    };
    const Item items[] = {
        {FlightPhase::Preflight, Kind::Flow, flow::CockpitPreparation},
        {FlightPhase::BeforeStart, Kind::Checklist, checklist::CockpitPreparation},
        {FlightPhase::BeforeStart, Kind::Flow, flow::BeforeStart},
        {FlightPhase::BeforeStart, Kind::Checklist, checklist::BeforeStart},
        {FlightPhase::AfterStart, Kind::Flow, flow::AfterStart},
        {FlightPhase::AfterStart, Kind::Checklist, checklist::AfterStart},
        {FlightPhase::AfterStart, Kind::Check, BRAKE_CHECK_ID},
        {FlightPhase::AfterStart, Kind::Check, FLIGHT_CONTROL_CHECK_ID},
        {FlightPhase::Taxi, Kind::Flow, flow::TaxiLights},
        {FlightPhase::Taxi, Kind::Checklist, checklist::Taxi},
        // the line-up is started from the taxi phase, entering the holding phase
        {FlightPhase::Taxi, Kind::Flow, flow::LineUp},
        {FlightPhase::BeforeTakeoff, Kind::Checklist, checklist::LineUp},
        {FlightPhase::AfterTakeoff, Kind::Flow, flow::GearUpLights},
        {FlightPhase::AfterTakeoff, Kind::Flow, flow::CleanConfiguration},
        {FlightPhase::Climb, Kind::Flow, flow::ClimbTenThousand},
        {FlightPhase::Descent, Kind::Flow, flow::DescentTenThousand},
        {FlightPhase::Descent, Kind::Checklist, checklist::Approach},
        {FlightPhase::Approach, Kind::Flow, flow::GearDownConfiguration},
        {FlightPhase::Approach, Kind::Checklist, checklist::Landing},
        {FlightPhase::AfterLanding, Kind::Flow, flow::AfterLanding},
        {FlightPhase::AfterLanding, Kind::Checklist, checklist::AfterLanding},
        {FlightPhase::AfterLanding, Kind::Flow, flow::TaxiLightsOff},
        {FlightPhase::Parking, Kind::Flow, flow::ParkingApuBleed},
        {FlightPhase::Parking, Kind::Flow, flow::Shutdown},
        {FlightPhase::Parking, Kind::Checklist, checklist::Parking},
        {FlightPhase::Securing, Kind::Flow, flow::Secure},
        {FlightPhase::Securing, Kind::Checklist, checklist::Securing},
    };
    for (const auto& item : items) {
        if (forward && item.phase < to) {
            switch (item.kind) {
                case Kind::Checklist: control.completeChecklist(item.id); break;
                case Kind::Flow: control.completeFlow(item.id); break;
                case Kind::Check: control.completeCheck(item.id); break;
            }
        } else if (!forward && item.phase >= to) {
            switch (item.kind) {
                case Kind::Checklist: control.forgetChecklist(item.id); break;
                case Kind::Flow: control.forgetFlow(item.id); break;
                case Kind::Check: control.forgetCheck(item.id); break;
            }
        }
    }

    if (forward && to > FlightPhase::Takeoff) {
        control.completeProcedure(TAKEOFF_PROCEDURE_ID);
    } else if (!forward && to <= FlightPhase::Taxi) {
        // as after a rejected takeoff
        control.resetProcedure(TAKEOFF_PROCEDURE_ID);
    }
}

domain::TimeMs A32xSop::preflightDurationMs() const {
    return PREFLIGHT_DURATION_MS;
}

std::vector<domain::PreflightEvent> A32xSop::preflightSchedule() const {
    return a32x::preflightSchedule();
}

std::vector<domain::Procedure> A32xSop::procedures() const {
    return {takeoffProcedure(), approachProcedure(), goAroundProcedure()};
}

std::vector<std::string> A32xSop::initiallyCompletedProcedures() const {
    return {APPROACH_PROCEDURE_ID, GO_AROUND_PROCEDURE_ID};
}

bool A32xSop::isProcedureActive(const std::string& id, const SopContext& context) const {
    const auto phase = phaseOf(context);
    if (id == TAKEOFF_PROCEDURE_ID) {
        if (phase == FlightPhase::Taxi) {
            return context.crew.isChecklistDone(checklist::Taxi) && context.crew.isFlowDone(flow::LineUp);
        }
        return in(phase, {FlightPhase::BeforeTakeoff, FlightPhase::Takeoff, FlightPhase::AfterTakeoff,
                          FlightPhase::Climb});
    }
    if (id == APPROACH_PROCEDURE_ID) {
        return phase == FlightPhase::Approach;
    }
    if (id == GO_AROUND_PROCEDURE_ID) {
        return in(phase, {FlightPhase::GoAround, FlightPhase::Climb});
    }
    return false;
}

std::vector<domain::FlowDefinition> A32xSop::flows() const {
    return pilotMonitoringFlows();
}

std::vector<domain::Checklist> A32xSop::checklists() const {
    return normalChecklists();
}

std::vector<std::unique_ptr<domain::InteractiveCheck>> A32xSop::createChecks() const {
    std::vector<std::unique_ptr<domain::InteractiveCheck>> checks;
    checks.push_back(std::make_unique<A32xBrakeCheck>());
    checks.push_back(std::make_unique<A32xFlightControlCheck>());
    return checks;
}

std::vector<std::unique_ptr<domain::CalloutMonitor>> A32xSop::createMonitors() const {
    std::vector<std::unique_ptr<domain::CalloutMonitor>> monitors;
    // no engine start monitor: the start is the user's, the phase follows it (nextPhase) and the PM makes no standard call
    monitors.push_back(std::make_unique<TenThousandMonitor>());
    monitors.push_back(std::make_unique<TransitionMonitor>());
    monitors.push_back(std::make_unique<LandingMonitor>());
    monitors.push_back(std::make_unique<app::crew::CabinMonitor>(std::make_shared<A32xCabinFacts>(cabinPanel_)));
    monitors.push_back(std::make_unique<app::crew::DispatcherMonitor>(loadSheetProfile()));
    return monitors;
}

std::optional<std::string> A32xSop::availableChecklist(const SopContext& context) {
    const auto& crew = context.crew;
    const auto& aircraft = context.aircraft;
    const auto pending = [&crew](const std::string& id) { return !crew.isChecklistDone(id); };

    switch (phaseOf(context)) {
        case FlightPhase::Preflight:
        case FlightPhase::TakeoffBriefing:
            // the COCKPIT PREPARATION checklist during the preparation (the countdown), as soon as the departure briefing is
            // done and the first officer has finished his cockpit preparation flow (the checklist checks what the flow sets:
            // ADIRS, the signs, the baro). Done early it stays done: the phase change at the end of the countdown keeps it,
            // and the beacon-triggered before start flow only needs it done
            if (pending(checklist::CockpitPreparation) && crew.isBriefingDone(domain::BriefingKind::Takeoff) &&
                crew.isFlowDone(flow::CockpitPreparation)) {
                return checklist::CockpitPreparation;
            }
            break;
        case FlightPhase::BeforeStart:
            if (pending(checklist::CockpitPreparation)) return checklist::CockpitPreparation;
            // the before start checklist follows the flow of the first officer, which starts when the captain switches
            // the beacon on (the push and start clearance)
            if (pending(checklist::BeforeStart) && crew.isFlowDone(flow::BeforeStart)) return checklist::BeforeStart;
            break;
        case FlightPhase::AfterStart:
        case FlightPhase::Taxi:
            if (!crew.isFlowDone(flow::AfterStart)) {
                break;
            }
            if (pending(checklist::AfterStart)) return checklist::AfterStart;
            // the taxi checklist needs the brake check and the flight control check
            if (pending(checklist::Taxi) && crew.isCheckDone(BRAKE_CHECK_ID) && crew.isCheckDone(FLIGHT_CONTROL_CHECK_ID)) {
                return checklist::Taxi;
            }
            break;
        case FlightPhase::BeforeTakeoff:
            // at the line-up
            if (pending(checklist::LineUp) && crew.isFlowDone(flow::LineUp)) return checklist::LineUp;
            break;
        case FlightPhase::Cruise:
        case FlightPhase::DescentPreparation:
        case FlightPhase::Descent:
            if (pending(checklist::Approach) && crew.isBriefingDone(domain::BriefingKind::Approach)) {
                return checklist::Approach;
            }
            break;
        case FlightPhase::Approach:
            if (pending(checklist::Approach) && crew.isBriefingDone(domain::BriefingKind::Approach)) {
                return checklist::Approach;
            }
            if (pending(checklist::Landing) && state::gearDown(aircraft) &&
                state::flapsPosition(aircraft) >= state::briefedLandingConf(aircraft)) {
                return checklist::Landing;
            }
            break;
        case FlightPhase::AfterLanding:
            if (pending(checklist::AfterLanding) && crew.isFlowDone(flow::AfterLanding)) return checklist::AfterLanding;
            break;
        case FlightPhase::Parking:
            // once the first officer has done his shutdown flow (engines off, beacon off)
            if (pending(checklist::Parking) && crew.isFlowDone(flow::Shutdown) && state::enginesShutDown(aircraft)) {
                return checklist::Parking;
            }
            break;
        case FlightPhase::Securing:
            if (pending(checklist::Securing) && crew.isFlowDone(flow::Secure)) return checklist::Securing;
            break;
        default: break;
    }
    return std::nullopt;
}

PrimaryAction A32xSop::primaryAction(const SopContext& context) const {
    const auto phase = phaseOf(context);
    const auto& crew = context.crew;
    // "Clear on the left" comes after the flight control check (after the AFTER START checklist), before the taxi
    if (taxiLightsOffered(context)) {
        return PrimaryAction::flow(flow::TaxiLights, "Clear on the left", "clearLeft");
    }
    // "Taxi lights off" during the taxi in, once the after landing checklist is done
    if (taxiLightsOffOffered(context)) {
        return PrimaryAction::flow(flow::TaxiLightsOff, "Taxi lights off", "taxiLightsOff");
    }
    // the brake check as soon as the aircraft starts to move, before the checklists still pending
    if (brakeCheckOffered(context)) {
        return PrimaryAction::check(BRAKE_CHECK_ID, "Brake check");
    }
    if (const auto id = availableChecklist(context)) {
        return PrimaryAction::checklist(*id, CHECKLIST_LABELS.at(*id));
    }
    // flight control check before or during the taxi, after the after start flow
    if (in(phase, {FlightPhase::AfterStart, FlightPhase::Taxi}) && !crew.isCheckDone(FLIGHT_CONTROL_CHECK_ID) &&
        crew.isFlowDone(flow::AfterStart)) {
        return PrimaryAction::check(FLIGHT_CONTROL_CHECK_ID, "Flight control check");
    }
    if (phase == FlightPhase::Taxi && crew.isChecklistDone(checklist::Taxi) && !crew.isFlowStarted(flow::LineUp)) {
        return PrimaryAction::flow(flow::LineUp, "Line-up", std::nullopt, FlightPhase::BeforeTakeoff);
    }
    if (const auto id = activeOrderProcedure(context)) {
        const auto* runner = crew.procedure(*id);
        if (const auto order = runner->nextOrderId()) {
            const bool takeoff = *order == "announceTakeoff";
            return PrimaryAction::order(*id, orderLabel(*order),
                                        takeoff ? std::optional(FlightPhase::Takeoff) : std::nullopt);
        }
    }
    return PrimaryAction::none();
}

std::optional<std::string> A32xSop::freeOrderProcedure(const SopContext& context) const {
    if (phaseOf(context) == FlightPhase::Approach && procedureState(context, APPROACH_PROCEDURE_ID) == ProcedureState::Running) {
        return APPROACH_PROCEDURE_ID;
    }
    return std::nullopt;
}

bool A32xSop::goAroundAvailable(const SopContext& context) const {
    // the final approach: the gear is down, until the touchdown (the go-around detected by the thrust takes over)
    return in(phaseOf(context), {FlightPhase::Approach, FlightPhase::Landing}) && state::airborne(context.aircraft) &&
           state::gearDown(context.aircraft);
}

bool A32xSop::minimumsContinueAvailable(const SopContext& context) const {
    if (!goAroundAvailable(context)) {
        return false;
    }
    const double minimums = state::briefedMinimums(context.aircraft).value_or(UNBRIEFED_MINIMUMS);
    return state::value(context.aircraft, var::RadioAltitude) <= minimums + MINIMUMS_MARGIN;
}

std::optional<std::string> A32xSop::activeOrderProcedure(const SopContext& context) const {
    for (const auto& id : {GO_AROUND_PROCEDURE_ID, APPROACH_PROCEDURE_ID, TAKEOFF_PROCEDURE_ID}) {
        if (procedureState(context, id) == ProcedureState::Running && isProcedureActive(id, context)) {
            return id;
        }
    }
    return std::nullopt;
}

domain::BriefingValues A32xSop::briefingVariables(domain::BriefingKind kind, domain::BriefingValues values) const {
    return a32x::briefingVariables(kind, std::move(values));
}

domain::Utterances A32xSop::briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values,
                                           const SopContext& context) const {
    auto speech = a32x::briefingSpeech(kind, values);
    // the captain closes the briefing: the user is the pilot flying, the virtual crew member the pilot monitoring
    const auto captain = context.virtualSeat == domain::Seat::Captain ? domain::CrewRole::PilotMonitoring
                                                                      : domain::CrewRole::PilotFlying;
    speech.push_back(domain::Utterance{captain,
                                       kind == domain::BriefingKind::Takeoff ? "brDepartureCompleted"
                                                                             : "brApproachCompleted",
                                       std::nullopt,
                                       {}});
    return speech;
}

}  // namespace vc::a32x
