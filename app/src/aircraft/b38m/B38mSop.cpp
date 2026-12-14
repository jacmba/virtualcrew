#include "B38mSop.h"

#include <cctype>
#include <cmath>
#include <map>

#include "B38mCabinFacts.h"
#include "B38mControls.h"
#include "B38mLoadSheet.h"
#include "B38mVariables.h"
#include "application/crew/CabinMonitor.h"
#include "application/crew/DispatcherMonitor.h"
#include "briefing/B38mBriefing.h"
#include "checklists/B38mChecklists.h"
#include "checks/FlightControlCheck.h"
#include "flows/B38mFlows.h"
#include "monitors/CalloutMonitors.h"
#include "procedures/EngineStartProcedure.h"
#include "procedures/TakeoffProcedure.h"

namespace vc::b38m {

using domain::FlightPhase;
using domain::PrimaryAction;
using domain::ProcedureState;
using domain::SopContext;
using domain::VariableReader;

namespace {

/** Role of the captain: the user is the pilot flying, the virtual crew member the pilot monitoring */
domain::CrewRole captainRole(const SopContext& context) {
    return context.virtualSeat == domain::Seat::Captain ? domain::CrewRole::PilotMonitoring
                                                         : domain::CrewRole::PilotFlying;
}

/** Ground speed above which the aircraft taxies, in knots */
constexpr double TAXI_SPEED = 3.0;
/** Indicated airspeed of the takeoff roll, in knots */
constexpr double TAKEOFF_ROLL_SPEED = 40.0;
/** Ground speed below which the aircraft taxies again after a rejected takeoff or a landing, in knots */
constexpr double RUNWAY_EXIT_SPEED = 30.0;
/** Ground speed of a stopped aircraft, in knots */
constexpr double STOPPED_SPEED = 1.0;
/** Cruise: above this altitude, level (vertical speed) and at the altitude selected on the MCP */
constexpr double CRUISE_MIN_ALTITUDE = 10000.0;
constexpr double LEVEL_VS = 300.0;
constexpr double LEVEL_ALTITUDE_TOLERANCE = 200.0;
/** Cruise: tolerance around the briefed cruise altitude (pressure altitude), in feet */
constexpr double BRIEFED_ALTITUDE_TOLERANCE = 300.0;
/** Cruise without briefed altitude: pressure altitude above the transition altitude, in feet */
constexpr double CRUISE_FALLBACK_ALTITUDE = 18000.0;
/** Descent: vertical speed below this value, in ft/min */
constexpr double DESCENT_VS = -1000.0;
/** Approach: below this altitude in descent */
constexpr double APPROACH_ALTITUDE = 10000.0;
constexpr double APPROACH_VS = -300.0;
/** Landing: below this radio altitude */
constexpr double LANDING_RADIO_ALTITUDE = 50.0;
/** Go-around: climbing at the go-around thrust */
constexpr double GO_AROUND_VS = 300.0;
/** Speedbrake stowed after landing, percent of the handle */
constexpr double SPEEDBRAKE_STOWED = 10.0;
/** "Continue" is accepted from this height above the minimums down, in feet (radio altitude) */
constexpr double MINIMUMS_MARGIN = 100.0;
/** Minimums when none is briefed, in feet */
constexpr double UNBRIEFED_MINIMUMS = 200.0;

const std::map<std::string, std::string> CHECKLIST_LABELS = {
    {checklist::BeforeStart, "BEFORE START checklist"},   {checklist::BeforeTaxi, "BEFORE TAXI checklist"},
    {checklist::BeforeTakeoff, "BEFORE TAKEOFF checklist"}, {checklist::AfterTakeoff, "AFTER TAKEOFF checklist"},
    {checklist::Descent, "DESCENT checklist"},              {checklist::Approach, "APPROACH checklist"},
    {checklist::Landing, "LANDING checklist"},              {checklist::Shutdown, "SHUTDOWN checklist"},
    {checklist::Secure, "SECURE checklist"},
};

FlightPhase phaseOf(const SopContext& context) {
    return context.crew.phase();
}

bool in(FlightPhase phase, std::initializer_list<FlightPhase> phases) {
    return std::find(phases.begin(), phases.end(), phase) != phases.end();
}

ProcedureState procedureState(const SopContext& context, const std::string& id) {
    const auto* runner = context.crew.procedure(id);
    return runner != nullptr ? runner->state() : ProcedureState::Completed;
}

double read(const VariableReader& aircraft, std::string_view name) {
    const double value = aircraft.read(name);
    return std::isnan(value) ? 0.0 : value;
}

bool landingConfiguration(const VariableReader& aircraft) {
    return state::gearDown(aircraft) && state::flapsIndex(aircraft) >= state::briefedLandingFlaps(aircraft);
}

bool goingAround(const VariableReader& aircraft) {
    return state::airborne(aircraft) && state::takeoffThrust(aircraft) &&
           read(aircraft, var::VerticalSpeed) > GO_AROUND_VS;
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
        state::onGround(aircraft) && !aircraft.isOn(var::ParkingBrake) &&
        read(aircraft, var::GroundSpeed) > TAXI_SPEED && state::bothEnginesRunning(aircraft)) {
        return FlightPhase::Taxi;
    }
    return std::nullopt;
}

/**
 * At the cruise level: the pressure altitude is at the briefed cruise altitude, or the indicated or pressure altitude is
 * at the altitude selected on the MCP (which the aircraft may not publish), or, with nothing briefed, the pressure
 * altitude is above the transition altitude
 */
bool atCruiseLevel(const VariableReader& aircraft, double indicatedAltitude) {
    // unknown pressure altitude: only the indicated altitude can be compared
    const double known = aircraft.read(var::PressureAltitude);
    const double pressure = std::isnan(known) ? -1.0e9 : known;
    if (const auto briefed = state::briefedFlightAltitude(aircraft);
        briefed && std::abs(pressure - *briefed) < BRIEFED_ALTITUDE_TOLERANCE) {
        return true;
    }
    const double selected = read(aircraft, var::SelectedAltitude);
    if (std::abs(indicatedAltitude - selected) < LEVEL_ALTITUDE_TOLERANCE ||
        std::abs(pressure - selected) < LEVEL_ALTITUDE_TOLERANCE) {
        return true;
    }
    return !state::briefedFlightAltitude(aircraft) && pressure >= CRUISE_FALLBACK_ALTITUDE;
}

/**
 * "Clear on the left / right" (taxi lights): offered once the before taxi checklist is done, while the aircraft is
 * not taxiing (stopped or about to move) and until the pilot flying asked for the before takeoff checklist or the line-up,
 * unless the runway turnoff and taxi lights are on already. The flow is offered once: asking for it, or switching the
 * lights on himself, ends the offer.
 */
bool taxiLightsOffered(const SopContext& context) {
    const auto& crew = context.crew;
    const auto& aircraft = context.aircraft;
    return in(phaseOf(context), {FlightPhase::AfterStart, FlightPhase::Taxi}) &&
           crew.isChecklistDone(checklist::BeforeTaxi) && !crew.isChecklistDone(checklist::BeforeTakeoff) &&
           !crew.isFlowStarted(flow::TaxiLights) && read(aircraft, var::GroundSpeed) < TAXI_SPEED &&
           !(state::runwayTurnoffLightsOn(aircraft) && state::taxiLightOn(aircraft));
}

}  // namespace

std::optional<FlightPhase> B38mSop::nextPhase(const SopContext& context) const {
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

    switch (phase) {
        case FlightPhase::Idle: return std::nullopt;
        case FlightPhase::Preflight:
            return crew.isPreflightComplete() ? std::optional(FlightPhase::BeforeStart) : std::nullopt;
        case FlightPhase::TakeoffBriefing: return FlightPhase::BeforeStart;
        case FlightPhase::BeforeStart: return std::nullopt;
        case FlightPhase::EngineStart:
            return state::bothEnginesRunning(aircraft) && !state::starting(aircraft)
                       ? std::optional(FlightPhase::AfterStart)
                       : std::nullopt;
        case FlightPhase::Takeoff:
            if (procedureState(context, TAKEOFF_PROCEDURE_ID) == ProcedureState::Aborted &&
                read(aircraft, var::GroundSpeed) < RUNWAY_EXIT_SPEED) {
                return FlightPhase::Taxi;  // rejected takeoff
            }
            if (state::airborne(aircraft) &&
                procedureState(context, TAKEOFF_PROCEDURE_ID) == ProcedureState::Completed) {
                return FlightPhase::AfterTakeoff;
            }
            return std::nullopt;
        case FlightPhase::AfterTakeoff:
            return crew.isChecklistDone(checklist::AfterTakeoff) && crew.isFlowDone(flow::AfterTakeoff)
                       ? std::optional(FlightPhase::Climb)
                       : std::nullopt;
        case FlightPhase::Climb: {
            const double altitude = read(aircraft, var::IndicatedAltitude);
            const double vs = read(aircraft, var::VerticalSpeed);
            if (crew.isBriefingDone(domain::BriefingKind::Approach) && altitude < APPROACH_ALTITUDE &&
                vs < APPROACH_VS) {
                return FlightPhase::Approach;  // a new approach after a go-around
            }
            if (altitude > CRUISE_MIN_ALTITUDE && std::abs(vs) < LEVEL_VS && atCruiseLevel(aircraft, altitude)) {
                return FlightPhase::Cruise;
            }
            return std::nullopt;
        }
        case FlightPhase::Cruise:
            if (crew.isBriefingDone(domain::BriefingKind::Approach)) {
                return FlightPhase::DescentPreparation;
            }
            return read(aircraft, var::VerticalSpeed) < DESCENT_VS ? std::optional(FlightPhase::Descent)
                                                                    : std::nullopt;
        case FlightPhase::DescentPreparation:
            return read(aircraft, var::VerticalSpeed) < DESCENT_VS ? std::optional(FlightPhase::Descent)
                                                                    : std::nullopt;
        case FlightPhase::Descent:
            return read(aircraft, var::IndicatedAltitude) < APPROACH_ALTITUDE &&
                           read(aircraft, var::VerticalSpeed) < APPROACH_VS
                       ? std::optional(FlightPhase::Approach)
                       : std::nullopt;
        case FlightPhase::Approach:
            if (goingAround(aircraft)) {
                return FlightPhase::GoAround;
            }
            if (state::onGround(aircraft) || read(aircraft, var::RadioAltitude) < LANDING_RADIO_ALTITUDE) {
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
            if (state::onGround(aircraft) && read(aircraft, var::GroundSpeed) < RUNWAY_EXIT_SPEED &&
                !aircraft.isOn(var::SpeedbrakeArmed) && read(aircraft, var::SpeedbrakeHandle) < SPEEDBRAKE_STOWED) {
                return FlightPhase::AfterLanding;
            }
            return std::nullopt;
        case FlightPhase::AfterLanding:
            return aircraft.isOn(var::ParkingBrake) && read(aircraft, var::GroundSpeed) < STOPPED_SPEED
                       ? std::optional(FlightPhase::Parking)
                       : std::nullopt;
        case FlightPhase::Parking:
            if (!crew.isChecklistDone(checklist::Shutdown)) {
                return std::nullopt;
            }
            // the aircraft is secured on the last flight of the day only, otherwise the flight ends at the parking
            return state::lastFlight(aircraft) ? FlightPhase::Securing : FlightPhase::Idle;
        case FlightPhase::Securing:
            return crew.isChecklistDone(checklist::Secure) ? std::optional(FlightPhase::Idle) : std::nullopt;
        default: return std::nullopt;
    }
}

domain::CrewOutput B38mSop::onPhaseChanged(FlightPhase from, FlightPhase to, const SopContext& context,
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
        control.forgetFlow(flow::GearDownLights);
        control.forgetFlow(flow::FinalApproach);
    }
    if (to > FlightPhase::EngineStart) {
        // the engines are started (by the orders of the captain or by himself)
        control.completeProcedure(ENGINE_START_PROCEDURE_ID);
    }
    if (to == FlightPhase::Taxi && from == FlightPhase::Takeoff) {
        // after a rejected takeoff, the line-up and the takeoff are done again
        control.forgetFlow(flow::LineUp);
        control.resetProcedure(TAKEOFF_PROCEDURE_ID);
    }
    return {};
}

std::vector<FlightPhase> B38mSop::phaseSequence() const {
    return {FlightPhase::Preflight,   FlightPhase::BeforeStart,  FlightPhase::EngineStart,
            FlightPhase::AfterStart,  FlightPhase::Taxi,         FlightPhase::BeforeTakeoff,
            FlightPhase::Takeoff,     FlightPhase::AfterTakeoff, FlightPhase::Climb,
            FlightPhase::Cruise,      FlightPhase::DescentPreparation, FlightPhase::Descent,
            FlightPhase::Approach,    FlightPhase::Landing,      FlightPhase::AfterLanding,
            FlightPhase::Parking,     FlightPhase::Securing};
}

void B38mSop::onPhaseForced(FlightPhase from, FlightPhase to, const SopContext& context,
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
        {FlightPhase::Preflight, Kind::Flow, flow::PreliminaryPreflight},
        {FlightPhase::Preflight, Kind::Flow, flow::ExteriorInspectionOut},
        {FlightPhase::Preflight, Kind::Flow, flow::ExteriorInspectionBack},
        {FlightPhase::Preflight, Kind::Flow, flow::OverheadPreflight},
        {FlightPhase::Preflight, Kind::Flow, flow::ForwardPanelPreflight},
        {FlightPhase::Preflight, Kind::Flow, flow::PedestalPreflight},
        {FlightPhase::BeforeStart, Kind::Checklist, checklist::BeforeStart},
        {FlightPhase::BeforeStart, Kind::Flow, flow::BeforeStart},
        {FlightPhase::AfterStart, Kind::Check, FLIGHT_CONTROL_CHECK_ID},
        {FlightPhase::AfterStart, Kind::Flow, flow::BeforeTaxi},
        // "Clear on the left / right" is offered from the before taxi checklist on
        {FlightPhase::AfterStart, Kind::Flow, flow::TaxiLights},
        {FlightPhase::AfterStart, Kind::Checklist, checklist::BeforeTaxi},
        {FlightPhase::Taxi, Kind::Checklist, checklist::BeforeTakeoff},
        // the line-up is started from the taxi phase, entering the holding phase
        {FlightPhase::Taxi, Kind::Flow, flow::LineUp},
        {FlightPhase::AfterTakeoff, Kind::Flow, flow::GearUpLights},
        {FlightPhase::AfterTakeoff, Kind::Flow, flow::PacksOn},
        {FlightPhase::AfterTakeoff, Kind::Flow, flow::AfterTakeoff},
        {FlightPhase::AfterTakeoff, Kind::Checklist, checklist::AfterTakeoff},
        {FlightPhase::Climb, Kind::Flow, flow::ClimbTenThousand},
        {FlightPhase::DescentPreparation, Kind::Flow, flow::CenterFuelPumpsOff},
        {FlightPhase::DescentPreparation, Kind::Flow, flow::DescentPreparation},
        {FlightPhase::Descent, Kind::Checklist, checklist::Descent},
        {FlightPhase::Descent, Kind::Flow, flow::DescentTenThousand},
        {FlightPhase::Approach, Kind::Flow, flow::GearDownLights},
        {FlightPhase::Approach, Kind::Flow, flow::FinalApproach},
        {FlightPhase::Approach, Kind::Checklist, checklist::Approach},
        {FlightPhase::Approach, Kind::Checklist, checklist::Landing},
        {FlightPhase::AfterLanding, Kind::Flow, flow::AfterLanding},
        // offered on request of the pilot flying until the shutdown
        {FlightPhase::Parking, Kind::Flow, flow::ParkingArrival},
        {FlightPhase::Parking, Kind::Flow, flow::TaxiLightsOff},
        {FlightPhase::Parking, Kind::Flow, flow::Shutdown},
        {FlightPhase::Parking, Kind::Checklist, checklist::Shutdown},
        {FlightPhase::Securing, Kind::Flow, flow::Secure},
        {FlightPhase::Securing, Kind::Checklist, checklist::Secure},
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

    if (!forward && to <= FlightPhase::EngineStart) {
        // the engines are started again
        control.resetProcedure(ENGINE_START_PROCEDURE_ID);
    }
    if (forward && to > FlightPhase::Takeoff) {
        control.completeProcedure(TAKEOFF_PROCEDURE_ID);
    } else if (!forward && to <= FlightPhase::Taxi) {
        // as after a rejected takeoff
        control.resetProcedure(TAKEOFF_PROCEDURE_ID);
    }
}

domain::TimeMs B38mSop::preflightDurationMs() const {
    return PREFLIGHT_DURATION_MS;
}

std::vector<domain::PreflightEvent> B38mSop::preflightSchedule() const {
    return b38m::preflightSchedule();
}

std::vector<domain::Procedure> B38mSop::procedures() const {
    return {engineStartProcedure(), takeoffProcedure(), approachProcedure(), goAroundProcedure()};
}

std::vector<std::string> B38mSop::initiallyCompletedProcedures() const {
    return {APPROACH_PROCEDURE_ID, GO_AROUND_PROCEDURE_ID};
}

bool B38mSop::isProcedureActive(const std::string& id, const SopContext& context) const {
    const auto phase = phaseOf(context);
    if (id == ENGINE_START_PROCEDURE_ID) {
        // led by the first officer once the before start checklist and flow are done; an engine started by the captain
        // before them is followed too
        if (phase == FlightPhase::BeforeStart) {
            return context.crew.isChecklistDone(checklist::BeforeStart) && context.crew.isFlowDone(flow::BeforeStart);
        }
        return phase == FlightPhase::EngineStart;
    }
    if (id == TAKEOFF_PROCEDURE_ID) {
        if (phase == FlightPhase::Taxi) {
            return context.crew.isChecklistDone(checklist::BeforeTakeoff);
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

std::vector<domain::FlowDefinition> B38mSop::flows() const {
    return pilotMonitoringFlows();
}

std::vector<domain::Checklist> B38mSop::checklists() const {
    return normalChecklists();
}

std::vector<std::unique_ptr<domain::InteractiveCheck>> B38mSop::createChecks() const {
    std::vector<std::unique_ptr<domain::InteractiveCheck>> checks;
    checks.push_back(std::make_unique<FlightControlCheck>());
    return checks;
}

std::vector<std::unique_ptr<domain::CalloutMonitor>> B38mSop::createMonitors() const {
    std::vector<std::unique_ptr<domain::CalloutMonitor>> monitors;
    monitors.push_back(std::make_unique<EngineStartMonitor>());
    monitors.push_back(std::make_unique<AltitudeMonitor>());
    monitors.push_back(std::make_unique<ApproachMonitor>());
    monitors.push_back(std::make_unique<RolloutMonitor>());
    monitors.push_back(std::make_unique<app::crew::CabinMonitor>(std::make_shared<B38mCabinFacts>()));
    monitors.push_back(std::make_unique<app::crew::DispatcherMonitor>(loadSheetProfile()));
    return monitors;
}

std::optional<std::string> B38mSop::availableChecklist(const SopContext& context) {
    const auto& crew = context.crew;
    const auto& aircraft = context.aircraft;
    const auto phase = phaseOf(context);
    const auto pending = [&crew](const std::string& id) { return !crew.isChecklistDone(id); };

    switch (phase) {
        case FlightPhase::BeforeStart:
            if (pending(checklist::BeforeStart)) return checklist::BeforeStart;
            break;
        case FlightPhase::AfterStart:
            if (pending(checklist::BeforeTaxi) && crew.isCheckDone(FLIGHT_CONTROL_CHECK_ID) &&
                crew.isFlowDone(flow::BeforeTaxi)) {
                return checklist::BeforeTaxi;
            }
            break;
        case FlightPhase::Taxi:
            if (pending(checklist::BeforeTaxi)) return checklist::BeforeTaxi;
            if (pending(checklist::BeforeTakeoff)) return checklist::BeforeTakeoff;
            break;
        case FlightPhase::AfterTakeoff:
            if (pending(checklist::AfterTakeoff) &&
                procedureState(context, TAKEOFF_PROCEDURE_ID) == ProcedureState::Completed) {
                return checklist::AfterTakeoff;
            }
            break;
        case FlightPhase::Cruise:
        case FlightPhase::DescentPreparation:
        case FlightPhase::Descent:
            if (pending(checklist::Descent) && crew.isBriefingDone(domain::BriefingKind::Approach) &&
                crew.isFlowDone(flow::DescentPreparation)) {
                return checklist::Descent;
            }
            if (phase == FlightPhase::Descent && crew.isChecklistDone(checklist::Descent) &&
                pending(checklist::Approach) && read(aircraft, var::IndicatedAltitude) < APPROACH_ALTITUDE) {
                return checklist::Approach;
            }
            break;
        case FlightPhase::Approach:
            if (pending(checklist::Descent) && crew.isBriefingDone(domain::BriefingKind::Approach) &&
                crew.isFlowDone(flow::DescentPreparation)) {
                return checklist::Descent;
            }
            if (pending(checklist::Approach)) return checklist::Approach;
            if (pending(checklist::Landing) && landingConfiguration(aircraft)) return checklist::Landing;
            break;
        case FlightPhase::Parking:
            if (pending(checklist::Shutdown) && state::enginesShutDown(aircraft)) return checklist::Shutdown;
            break;
        case FlightPhase::Securing:
            if (pending(checklist::Secure) && crew.isFlowDone(flow::Secure)) return checklist::Secure;
            break;
        default: break;
    }
    return std::nullopt;
}

PrimaryAction B38mSop::primaryAction(const SopContext& context) const {
    const auto phase = phaseOf(context);
    const auto& crew = context.crew;

    // "Clear on the left" comes before the before takeoff checklist, which it does not block more than once
    if (taxiLightsOffered(context)) {
        return PrimaryAction::flow(flow::TaxiLights, "Clear on the left", "clearLeft");
    }
    if (const auto id = availableChecklist(context)) {
        return PrimaryAction::checklist(*id, CHECKLIST_LABELS.at(*id));
    }
    if (phase == FlightPhase::AfterStart && !crew.isCheckDone(FLIGHT_CONTROL_CHECK_ID)) {
        return PrimaryAction::check(FLIGHT_CONTROL_CHECK_ID, "Flight control check");
    }
    if (phase == FlightPhase::Taxi && crew.isChecklistDone(checklist::BeforeTakeoff) &&
        !crew.isFlowStarted(flow::LineUp)) {
        return PrimaryAction::flow(flow::LineUp, "Line-up", std::nullopt, FlightPhase::BeforeTakeoff);
    }
    // once the first officer has done the after landing flow, until the shutdown
    if ((phase == FlightPhase::AfterLanding ||
         (phase == FlightPhase::Parking && !crew.isFlowStarted(flow::Shutdown))) &&
        crew.isFlowDone(flow::AfterLanding) && !crew.isFlowStarted(flow::TaxiLightsOff)) {
        return PrimaryAction::flow(flow::TaxiLightsOff, "Taxi lights off", "taxiLightsOff");
    }
    if (const auto id = activeOrderProcedure(context)) {
        const auto* runner = context.crew.procedure(*id);
        // the second engine is offered once the first one is stable, not before
        if (const auto order = runner->nextOrderId();
            order && (*id != ENGINE_START_PROCEDURE_ID || runner->nextOrderAvailable(context.aircraft))) {
            const bool takeoff = *order == "announceTakeoff";
            return PrimaryAction::order(*id, orderLabel(*order),
                                        takeoff ? std::optional(FlightPhase::Takeoff) : std::nullopt);
        }
    }
    return PrimaryAction::none();
}

std::optional<std::string> B38mSop::freeOrderProcedure(const SopContext& context) const {
    if (phaseOf(context) == FlightPhase::Approach && procedureState(context, APPROACH_PROCEDURE_ID) == ProcedureState::Running) {
        return APPROACH_PROCEDURE_ID;
    }
    return std::nullopt;
}

bool B38mSop::goAroundAvailable(const SopContext& context) const {
    // the final approach: the gear is down, until the touchdown (the go-around detected by the thrust takes over)
    return in(phaseOf(context), {FlightPhase::Approach, FlightPhase::Landing}) && state::airborne(context.aircraft) &&
           state::gearDown(context.aircraft);
}

std::vector<domain::PhraseId> B38mSop::goAroundPhrases() const {
    return {"goAroundFlapsFifteen", "goAroundFlaps"};
}

bool B38mSop::minimumsContinueAvailable(const SopContext& context) const {
    if (!goAroundAvailable(context)) {
        return false;
    }
    const double minimums = state::briefedMinimums(context.aircraft).value_or(UNBRIEFED_MINIMUMS);
    return read(context.aircraft, var::RadioAltitude) <= minimums + MINIMUMS_MARGIN;
}

std::optional<std::string> B38mSop::activeOrderProcedure(const SopContext& context) const {
    for (const auto& id :
         {GO_AROUND_PROCEDURE_ID, APPROACH_PROCEDURE_ID, TAKEOFF_PROCEDURE_ID, ENGINE_START_PROCEDURE_ID}) {
        if (procedureState(context, id) == ProcedureState::Running && isProcedureActive(id, context)) {
            return id;
        }
    }
    return std::nullopt;
}

domain::BriefingValues B38mSop::briefingVariables(domain::BriefingKind kind, domain::BriefingValues values) const {
    const auto upper = [](std::string text) {
        for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return text;
    };
    if (kind == domain::BriefingKind::Approach) {
        // last flight of the day: YES is 1, otherwise 0
        const auto last = values.find(briefed::LastFlight);
        values[briefed::LastFlight] = last != values.end() && upper(last->second) == "YES" ? "1" : "0";
        // the landing autobrake MAX is read as 4 (1, 2, 3 as they are)
        const auto it = values.find(briefed::Autobrake);
        if (it != values.end() && upper(it->second) == "MAX") {
            it->second = std::to_string(static_cast<int>(autobrake::BriefedMax));
        }
    } else {
        // the anti-ice after start: OFF, ENG, ENG+WING → antiIce::
        if (const auto ice = values.find(briefed::AntiIce); ice != values.end()) {
            const std::string text = upper(ice->second);
            const int setting = text.find("WING") != std::string::npos ? antiIce::EngineAndWing
                                : text.find("ENG") != std::string::npos ? antiIce::Engine
                                                                        : antiIce::Off;
            ice->second = std::to_string(setting);
        }
        // the packs for the takeoff: OFF is 0, ON is 1 (takeoffPacks::)
        if (const auto packs = values.find(briefed::TakeoffPacks); packs != values.end()) {
            packs->second = std::to_string(upper(packs->second) == "ON" ? takeoffPacks::On : takeoffPacks::Off);
        }
        // the order of the engine starts: "2 then 1" is startSequence::TwoThenOne, "1 then 2" OneThenTwo
        if (const auto sequence = values.find(briefed::StartSequence); sequence != values.end()) {
            sequence->second = std::to_string(sequence->second.starts_with("1") ? startSequence::OneThenTwo
                                                                                : startSequence::TwoThenOne);
        }
        // the initial and cruise altitudes as a flight level, e.g. FL350 → 35000 feet
        for (const auto* key : {briefed::InitialAltitude, briefed::CruiseAltitude}) {
            if (const auto it = values.find(key); it != values.end()) {
                const std::string text = upper(it->second);
                if (text.starts_with("FL")) {
                    try {
                        it->second = std::to_string(std::stoi(text.substr(2)) * 100);
                    } catch (const std::exception&) {
                        it->second.clear();
                    }
                }
            }
        }
        // the heading bug is the heading of the runway: 27L is 270, 09 is 90, 36 is 360
        if (const auto runway = values.find("runway"); runway != values.end()) {
            std::size_t digits = 0;
            while (digits < runway->second.size() &&
                   std::isdigit(static_cast<unsigned char>(runway->second[digits]))) {
                ++digits;
            }
            if (digits > 0 && digits <= 2) {
                const int number = std::stoi(runway->second.substr(0, digits));
                if (number >= 1 && number <= 36) {
                    values[briefed::RunwayHeading] = std::to_string(number * 10);
                }
            }
        }
    }
    return values;
}

domain::Utterances B38mSop::briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values,
                                           const SopContext& context) const {
    auto speech = b38m::briefingSpeech(kind, values);
    // the captain closes the briefing
    speech.push_back(domain::Utterance{captainRole(context), kind == domain::BriefingKind::Takeoff
                                                                 ? "brDepartureCompleted"
                                                                 : "brApproachCompleted",
                                       std::nullopt,
                                       {}});
    // the virtual crew member opens the LEGS page of his CDU to follow the briefing
    if (!speech.empty()) {
        auto& first = speech.front();
        first.actions.push_back(domain::Gesture{controls::fmcLegsPage(context.virtualSeat), std::nullopt});
    }
    return speech;
}

domain::Utterances B38mSop::spokenBriefingStart(domain::BriefingKind kind, const SopContext& context) const {
    (void)kind;
    // as in the briefing read by the crew: the virtual crew member opens the LEGS page of his CDU to follow it
    auto goAhead = domain::Utterance::pm("goAhead");
    goAhead.actions.push_back(domain::Gesture{controls::fmcLegsPage(context.virtualSeat), std::nullopt});
    return {std::move(goAhead)};
}

}  // namespace vc::b38m
