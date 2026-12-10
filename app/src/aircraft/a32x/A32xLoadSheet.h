#pragma once

#include "application/crew/LoadSheetBuilder.h"

namespace vc::a32x {

/**
 * Typical limits of the Fenix A320 family, in kilograms. The Fenix lets the operator choose the weight variant, so
 * these are TYPICAL values, not the ones of the aircraft loaded (the simulator MTOW is used when plausible).
 */
namespace limits {
inline constexpr double A319MaxZeroFuelWeight = 58500.0;
inline constexpr double A319MaxLandingWeight = 62500.0;
inline constexpr double A319MaxTakeoffWeight = 75500.0;
inline constexpr double A320MaxZeroFuelWeight = 62500.0;
inline constexpr double A320MaxLandingWeight = 66000.0;
inline constexpr double A320MaxTakeoffWeight = 78000.0;
inline constexpr double A321MaxZeroFuelWeight = 73800.0;
inline constexpr double A321MaxLandingWeight = 77800.0;
inline constexpr double A321MaxTakeoffWeight = 93500.0;
inline constexpr double PassengerWeight = 84.0;
}  // namespace limits

/** Variant for the profile */
enum class Variant { A319, A320, A321 };

/** The A32X in the shared load sheet: typical limits of the variant, no trim table */
app::crew::LoadSheetProfile loadSheetProfile(Variant variant = Variant::A320);

/** Variant from the Fenix aircraft type (2 A319, 3 A320, 4 A321; anything else: A320) */
Variant variantOf(int aircraftType);

}  // namespace vc::a32x
