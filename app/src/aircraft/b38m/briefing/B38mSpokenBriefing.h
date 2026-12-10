#pragma once

#include <string_view>

#include "domain/Sop.h"

namespace vc::b38m {

/**
 * What the captain said in a briefing, as the values of the briefing form (by field key). `transcript` is the text the
 * speech recognizer heard in free dictation (lowercase words, numbers as words). Only what is recognized is returned;
 * everything else (the engine failure procedure, the threats, free talk) is ignored, and a value that is not valid for
 * its field is skipped. A later mention of a field overrides the earlier one.
 *
 * Takeoff: runway (27L), flaps, V1/VR/V2, initial altitude, QNH, cruise altitude, landing elevation, packs, start
 * sequence, anti-ice. Approach: approach type, runway, minimums, landing flaps, autobrake, VREF, go-around altitude,
 * last flight. Altitudes are feet ("5000") or flight levels ("FL070").
 */
domain::BriefingValues parseSpokenBriefing(domain::BriefingKind kind, std::string_view transcript);

}  // namespace vc::b38m
