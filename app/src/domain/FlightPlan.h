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
    /** Operating empty weight of the airframe of the plan (SimBrief: weights.oew; it includes the crew) */
    std::optional<double> oewKg;
    /** Weight of one passenger with the hand baggage (SimBrief: weights.pax_weight) */
    std::optional<double> paxUnitWeightKg;
    /** Baggage and freight in the holds (SimBrief: weights.cargo) */
    std::optional<double> cargoKg;
    /** Passengers, baggage and freight (SimBrief: weights.payload) */
    std::optional<double> payloadKg;
    /** When SimBrief generated the plan, seconds since 1970 (UTC) */
    std::optional<long long> generatedUnix;
};

}  // namespace vc::domain
