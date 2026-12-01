#include "B38mSop.h"

#include "B38mVariables.h"
#include "procedures/TakeoffProcedure.h"

namespace vc::b38m {

using domain::FlightPhase;
using domain::PrimaryAction;

namespace {

/** Ground speed above which the aircraft taxies, in knots */
constexpr double TAXI_SPEED = 3.0;
/** Speed above which the takeoff roll is started, in knots */
constexpr double TAKEOFF_ROLL_SPEED = 40.0;
/** Radio altitude above which the after takeoff phase ends, in feet */
constexpr double CLIMB_ALTITUDE = 1500.0;
/** Ground speed below which the aircraft taxies again after a rejected takeoff, in knots */
constexpr double REJECTED_TAKEOFF_TAXI_SPEED = 30.0;

bool onGround(const domain::VariableReader& aircraft) {
    return aircraft.isOn(var::OnGround);
}

}  // namespace

std::optional<FlightPhase> B38mSop::nextPhase(const domain::SopContext& context) const {
    const auto& aircraft = context.aircraft;
    const double groundSpeed = aircraft.read(var::GroundSpeed);
    const double airspeed = aircraft.read(var::IndicatedAirspeed);

    switch (context.crew.phase()) {
        case FlightPhase::Idle: return std::nullopt;
        case FlightPhase::Preflight:
        case FlightPhase::TakeoffBriefing:
        case FlightPhase::BeforeStart:
        case FlightPhase::EngineStart:
        case FlightPhase::AfterStart:
            if (onGround(aircraft) && !aircraft.isOn(var::ParkingBrake) && groundSpeed > TAXI_SPEED) {
                return FlightPhase::Taxi;
            }
            return std::nullopt;
        case FlightPhase::Taxi:
        case FlightPhase::BeforeTakeoff:
            if (onGround(aircraft) && airspeed > TAKEOFF_ROLL_SPEED) {
                return FlightPhase::Takeoff;
            }
            return std::nullopt;
        case FlightPhase::Takeoff:
            if (!onGround(aircraft)) {
                return FlightPhase::AfterTakeoff;
            }
            if (const auto* takeoff = context.crew.procedure(TAKEOFF_PROCEDURE_ID);
                takeoff != nullptr && takeoff->state() == domain::ProcedureState::Aborted &&
                groundSpeed < REJECTED_TAKEOFF_TAXI_SPEED) {
                // rejected takeoff, back to the taxi
                return FlightPhase::Taxi;
            }
            return std::nullopt;
        case FlightPhase::AfterTakeoff:
            if (aircraft.read(var::RadioAltitude) > CLIMB_ALTITUDE &&
                aircraft.read(var::FlapsHandleIndex) == flaps::Up) {
                return FlightPhase::Climb;
            }
            return std::nullopt;
        default: return std::nullopt;
    }
}

domain::CrewOutput B38mSop::onPhaseChanged(FlightPhase from, FlightPhase to, const domain::SopContext& context,
                                           domain::CrewControl& control) const {
    (void)from;
    (void)context;
    (void)control;
    (void)to;
    return {};
}

std::vector<domain::Procedure> B38mSop::procedures() const {
    return {takeoffProcedure()};
}

bool B38mSop::isProcedureActive(const std::string& id, const domain::SopContext& context) const {
    if (id == TAKEOFF_PROCEDURE_ID) {
        const auto phase = context.crew.phase();
        return phase == FlightPhase::Taxi || phase == FlightPhase::BeforeTakeoff || phase == FlightPhase::Takeoff ||
               phase == FlightPhase::AfterTakeoff || phase == FlightPhase::Climb;
    }
    return false;
}

PrimaryAction B38mSop::primaryAction(const domain::SopContext& context) const {
    if (const auto id = activeOrderProcedure(context)) {
        const auto* runner = context.crew.procedure(*id);
        if (const auto order = runner->nextOrderId()) {
            return PrimaryAction::order(*id, orderLabel(*order),
                                        *order == "announceTakeoff" ? std::optional(FlightPhase::Takeoff)
                                                                    : std::nullopt);
        }
    }
    return PrimaryAction::none();
}

std::optional<std::string> B38mSop::activeOrderProcedure(const domain::SopContext& context) const {
    const auto* takeoff = context.crew.procedure(TAKEOFF_PROCEDURE_ID);
    if (takeoff != nullptr && takeoff->state() == domain::ProcedureState::Running &&
        isProcedureActive(TAKEOFF_PROCEDURE_ID, context)) {
        return TAKEOFF_PROCEDURE_ID;
    }
    return std::nullopt;
}

domain::Utterances B38mSop::briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values,
                                           const domain::SopContext& context) const {
    (void)kind;
    (void)values;
    (void)context;
    return {};
}

}  // namespace vc::b38m
