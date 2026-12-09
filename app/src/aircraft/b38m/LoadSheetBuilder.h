#pragma once

#include <string>

#include "domain/LoadSheet.h"
#include "domain/VariableReader.h"

namespace vc::b38m {

/** Published limits of the Boeing 737-8 (MAX 8), in kilograms (Boeing airport planning data) */
namespace limits {
inline constexpr double MaxZeroFuelWeight = 65952.0;
inline constexpr double MaxLandingWeight = 69308.0;
inline constexpr double MaxTakeoffWeight = 82191.0;
/** Standard passenger weight including hand baggage, in kilograms */
inline constexpr double PassengerWeight = 84.0;
}  // namespace limits

/**
 * How the payload stations of the simulator are told apart, from their names: a hold (cargo, baggage, hold, freight),
 * the crew (pilot, captain, first officer, crew, flight deck), or a passenger section (any other name). A station
 * without name cannot be classified.
 */
enum class StationKind { Passengers, Cargo, Crew, Unknown };
StationKind classifyStation(const std::string& name);

/**
 * Approximate stabilizer trim for takeoff of the 737-8 (flaps 5), in units, from the CG in percent MAC: a linear fit of
 * the shape of the FCOM table (about 7.2 units at 8 % MAC, 5.0 at 20 %, 3.2 at 30 %), rounded to a quarter of a unit.
 * It is an approximation to print on the sheet, not the performance figure of the aircraft.
 */
double approximateStabTrim(double macPercent);

/**
 * Builds the load sheet from what the simulator tells: total weight, empty weight, fuel, the payload stations, the
 * CG, the maximum weight, the registration, the date. Missing values stay empty.
 *
 * - ZFW = total weight - fuel; TOW = total weight (the taxi fuel is not deducted); DOW = empty weight + crew stations.
 * - Passengers = weight of the passenger stations / 84 kg, rounded; cargo = weight of the hold stations.
 * - Maximum weights: MTOW of the simulator (A:MAX GROSS WEIGHT) if plausible, else the published figure; MZFW and
 *   MLW are the published figures (see `limits`), the simulator does not expose them.
 * - The CG of the simulator is the current one, so it is printed as the CG at takeoff weight; the CG at zero fuel is
 *   not known. Trip fuel and landing weight are not known (no flight plan in the simulator).
 */
domain::LoadSheet buildLoadSheet(const domain::VariableReader& aircraft);

}  // namespace vc::b38m
