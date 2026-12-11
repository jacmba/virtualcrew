#pragma once

#include <vector>

#include "application/AircraftModule.h"
#include "domain/Sop.h"

namespace vc::a32x {

/**
 * Fields of the departure and arrival briefings of the Fenix A320 family, with the takeoff speeds of the MCDU as
 * defaults (N_MISC_PERF_TO_V1/VR/V2, empty while the Fenix has none).
 *
 * Departure: runway, SID, initial altitude, transition altitude, CONF ("1+F", "2", "3"), FLEX temperature or "TOGA",
 * V1, VR, V2, packs for the takeoff (OFF/ON), engine failure procedure, threats.
 * Arrival: runway, transition level (FL number, 70 is FL070; derived from the transition altitude when empty), approach, minimums, landing CONF ("3", "FULL"), autobrake (LO, MED, MAX), VAPP, go-around altitude,
 * last flight of the day (NO/YES), threats.
 */
std::vector<app::BriefingField> briefingFields(domain::BriefingKind kind, const domain::VariableReader& aircraft);

/**
 * The values of the briefing as the SOP reads them (numeric, see briefed:: in A32xVariables.h): CONF "1+F" is 1, "FULL"
 * is 4; packs OFF is packsOff 1; autobrake LO, MED, MAX is 1, 2, 3; last flight YES is 1. Values that are already
 * numeric are kept.
 */
domain::BriefingValues briefingVariables(domain::BriefingKind kind, domain::BriefingValues values);

/**
 * The briefing said by the pilot flying: "Are you ready for the departure briefing?" ... "Go ahead", the items with
 * the values in radiotelephony words, free text items confirmed with a generic phrase, "Any questions?" ... "No
 * questions".
 */
domain::Utterances briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values);

}  // namespace vc::a32x
