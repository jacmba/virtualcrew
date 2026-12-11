#pragma once

#include "domain/Sop.h"

namespace vc::app::crew {

/** Duration of the preflight the shared timings (cabin crew, dispatcher) are written for: the 737's 30 minutes */
inline constexpr domain::TimeMs REFERENCE_PREFLIGHT_MS = 30 * 60 * 1000;

/**
 * A preflight time of the shared crew events, written for the reference 30 minutes, scaled to the preflight of the
 * aircraft (a 20 minute preparation brings every event at two thirds of the time). The reference duration gives the
 * time unchanged; an aircraft without a countdown (duration 0) keeps the absolute time.
 */
[[nodiscard]] inline domain::TimeMs scaledPreflightTime(domain::TimeMs referenceTime, domain::TimeMs preflightDuration) {
    if (preflightDuration <= 0) {
        return referenceTime;
    }
    return referenceTime * preflightDuration / REFERENCE_PREFLIGHT_MS;
}

}  // namespace vc::app::crew
