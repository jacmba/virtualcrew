#pragma once

#include <string_view>

namespace vc::domain {

/**
 * Phases of a flight as seen by the crew, common to the SOP of the supported aircraft. The transitions are defined by
 * the SOP of each aircraft module.
 */
enum class FlightPhase {
    /** No flight in progress */
    Idle,
    /** Cockpit preparation, up to the takeoff briefing */
    Preflight,
    /** Takeoff briefing */
    TakeoffBriefing,
    /** Before pushback or start */
    BeforeStart,
    EngineStart,
    AfterStart,
    Taxi,
    /** At the holding point, line-up */
    BeforeTakeoff,
    Takeoff,
    AfterTakeoff,
    Climb,
    Cruise,
    /** Descent preparation and approach briefing */
    DescentPreparation,
    Descent,
    Approach,
    Landing,
    GoAround,
    AfterLanding,
    Parking,
    Securing,
};

std::string_view toString(FlightPhase phase);

}  // namespace vc::domain
