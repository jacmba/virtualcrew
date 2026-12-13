#pragma once

#include <string>

#include "domain/FlightPlan.h"
#include "domain/LoadSheet.h"
#include "domain/VariableReader.h"

namespace vc::app::crew {

/**
 * What differs between aircraft in the load sheet: the type printed on it, the published weight limits (kilograms), the
 * weight of a passenger and the trim table. The weights and the payload stations themselves are standard variables
 * (see CrewVariables.h).
 */
struct LoadSheetProfile {
    /** Type printed on the sheet, e.g. "B737-8" */
    std::string aircraftType;
    double maxZeroFuelWeight = 0.0;
    double maxLandingWeight = 0.0;
    double maxTakeoffWeight = 0.0;
    /** A maximum weight of the simulator below this is not one of this aircraft: the published figure is used */
    double minPlausibleMtow = 0.0;
    /** Standard passenger weight including hand baggage, in kilograms */
    double passengerWeight = 84.0;
    /** Approximate stabilizer trim for takeoff in units from the CG in percent MAC; none: the sheet has no trim */
    double (*stabTrim)(double macPercent) = nullptr;
};

/**
 * How the payload stations of the simulator are told apart, from their names: a hold (cargo, baggage, hold, freight),
 * the crew (pilot, captain, first officer, crew, flight deck), or a passenger section (any other name). A station
 * without name cannot be classified.
 */
enum class StationKind { Passengers, Cargo, Crew, Unknown };
StationKind classifyStation(const std::string& name);

/**
 * Builds the load sheet from what the simulator tells: total weight, empty weight, fuel, the payload stations, the
 * CG, the maximum weight, the registration, the date. Missing values stay empty.
 *
 * - ZFW = total weight - fuel; TOW = total weight (the taxi fuel is not deducted); DOW = empty weight + crew stations.
 * - Passengers = weight of the passenger stations / passenger weight of the profile (84 kg), rounded; cargo = weight of the hold stations.
 * - Maximum weights: MTOW of the simulator (A:MAX GROSS WEIGHT) if plausible, else the published figure; MZFW and
 *   MLW are the published figures of the profile, the simulator does not expose them.
 * - The CG of the simulator is the current one, so it is printed as the CG at takeoff weight; the CG at zero fuel is
 *   not known.
 * - The simulator does not know the flight plan: without `plan` the trip fuel and the landing weight stay empty. With
 *   the plan (the latest SimBrief OFP, already checked with flightPlanUsable) see applyFlightPlan.
 */
domain::LoadSheet buildLoadSheet(const domain::VariableReader& aircraft, const LoadSheetProfile& profile,
                                 const domain::FlightPlan* plan = nullptr);

/**
 * Completes a sheet with the flight plan, the SimBrief OFP taking precedence over what the aircraft says (the weights
 * of the simulator are often inaccurate): DOW (OEW), passengers, cargo, ZFW, take off fuel, TOW, trip fuel, landing
 * weight (the plan's, else TOW - trip fuel), the three maximum weights, the traffic load, registration, airline and
 * flight number. The underload and the limiting weight are computed again. A value the plan does not give leaves the
 * sheet as it is (the aircraft's value is the fallback); the CG (MACs) and the trim are not in the plan and stay the
 * aircraft's. `LoadSheet::fromPlan` lists what came from the plan. `passengerWeightKg` weighs the passengers when the
 * plan gives no weight per passenger.
 */
void applyFlightPlan(domain::LoadSheet& sheet, const domain::FlightPlan& plan, double passengerWeightKg = 84.0);

}  // namespace vc::app::crew
