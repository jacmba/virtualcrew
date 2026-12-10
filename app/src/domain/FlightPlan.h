#pragma once

#include <optional>
#include <string>

namespace vc::domain {

/**
 * The part of the pilot's flight plan (the latest SimBrief OFP) the crew uses. Weights and fuel in kilograms (converted
 * from pounds by the adapter); a value the plan does not give is nullopt, never invented.
 */
struct FlightPlan {
    std::string registration;
    std::string airlineIcao;
    std::string flightNumber;
    std::string origin;
    std::string destination;
    /** ICAO type of the aircraft of the plan, e.g. "B38M" */
    std::string aircraftIcao;

    /** Fuel burned from takeoff to landing */
    std::optional<double> tripFuelKg;
    std::optional<double> plannedRampFuelKg;
    std::optional<double> plannedTakeoffFuelKg;
    std::optional<double> estZfwKg;
    std::optional<double> estTowKg;
    std::optional<double> estLdwKg;
    std::optional<double> maxZfwKg;
    std::optional<double> maxTowKg;
    std::optional<double> maxLdwKg;
    std::optional<int> paxCount;
    /** When SimBrief generated the plan, seconds since 1970 (UTC) */
    std::optional<long long> generatedUnix;
};

}  // namespace vc::domain
