#pragma once

#include "application/crew/LoadSheetBuilder.h"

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
 * Approximate stabilizer trim for takeoff of the 737-8 (flaps 5), in units, from the CG in percent MAC: a linear fit of
 * the shape of the FCOM table (about 7.2 units at 8 % MAC, 5.0 at 20 %, 3.2 at 30 %), rounded to a quarter of a unit.
 * It is an approximation to print on the sheet, not the performance figure of the aircraft.
 */
double approximateStabTrim(double macPercent);

/** The 737-8 in the shared load sheet: type, limits and trim table */
app::crew::LoadSheetProfile loadSheetProfile();

/** The load sheet of the 737-8 from what the simulator tells (see app::crew::buildLoadSheet) */
domain::LoadSheet buildLoadSheet(const domain::VariableReader& aircraft);

}  // namespace vc::b38m
