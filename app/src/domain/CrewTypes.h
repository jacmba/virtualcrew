#pragma once

#include <cstdint>
#include <string_view>

namespace vc::domain {

/** Time in milliseconds. The domain never reads a clock: the time is an input of every update. */
using TimeMs = std::int64_t;

/** Role of a crew member in the current flight, as defined by the SOP */
enum class CrewRole { PilotFlying, PilotMonitoring };

/** Seat occupied by a crew member */
enum class Seat { Captain, FirstOfficer };

/** Buttons of the pilot flying */
enum class CrewInput { Primary, Secondary };

constexpr Seat otherSeat(Seat seat) {
    return seat == Seat::Captain ? Seat::FirstOfficer : Seat::Captain;
}

constexpr std::string_view toString(CrewRole role) {
    return role == CrewRole::PilotFlying ? "PF" : "PM";
}

constexpr std::string_view toString(Seat seat) {
    return seat == Seat::Captain ? "CAPT" : "FO";
}

}  // namespace vc::domain
