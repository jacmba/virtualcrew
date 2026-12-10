#pragma once

#include <functional>
#include <optional>
#include <string>

#include "domain/FlightPlan.h"

namespace vc::app {

/** Outcome of a flight plan fetch */
struct FlightPlanResult {
    /** The plan; nullopt on failure (see `error`) */
    std::optional<domain::FlightPlan> plan;
    /** Short reason of the failure, for the log; empty on success */
    std::string error;
    /** Wall clock (seconds since 1970 UTC) when the answer arrived, to tell how old the plan is */
    long long receivedAtUnix = 0;
};

/**
 * Source of the pilot's flight plan (driven port), the latest SimBrief OFP of a user. Asynchronous: `done` is called
 * exactly once, later, from the thread of the session (the event loop of the application), also on failure.
 */
class FlightPlanPort {
public:
    virtual ~FlightPlanPort() = default;

    virtual void fetchLatest(const std::string& username, std::function<void(FlightPlanResult)> done) = 0;
};

}  // namespace vc::app
