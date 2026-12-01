#include "FlightPhase.h"

namespace vc::domain {

std::string_view toString(FlightPhase phase) {
    switch (phase) {
        case FlightPhase::Idle: return "Idle";
        case FlightPhase::Preflight: return "Preflight";
        case FlightPhase::TakeoffBriefing: return "Takeoff briefing";
        case FlightPhase::BeforeStart: return "Before start";
        case FlightPhase::EngineStart: return "Engine start";
        case FlightPhase::AfterStart: return "After start";
        case FlightPhase::Taxi: return "Taxi";
        case FlightPhase::BeforeTakeoff: return "Before takeoff";
        case FlightPhase::Takeoff: return "Takeoff";
        case FlightPhase::AfterTakeoff: return "After takeoff";
        case FlightPhase::Climb: return "Climb";
        case FlightPhase::Cruise: return "Cruise";
        case FlightPhase::DescentPreparation: return "Descent preparation";
        case FlightPhase::Descent: return "Descent";
        case FlightPhase::Approach: return "Approach";
        case FlightPhase::Landing: return "Landing";
        case FlightPhase::GoAround: return "Go-around";
        case FlightPhase::AfterLanding: return "After landing";
        case FlightPhase::Parking: return "Parking";
        case FlightPhase::Securing: return "Securing";
    }
    return "Unknown";
}

}  // namespace vc::domain
