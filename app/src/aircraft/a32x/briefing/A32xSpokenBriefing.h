#pragma once

#include <string_view>

#include "domain/Sop.h"

namespace vc::a32x {

/**
 * What the captain said in an A320 briefing, as the values of the briefing form (by field key, see briefingFields).
 * `transcript` is the text the English speech recognizer heard in free dictation. Only what is recognized is returned;
 * everything else (the engine failure procedure, the threats, free talk) is ignored, and a value that is not valid for
 * its field is skipped. A later mention of a field overrides the earlier one.
 *
 * Departure: runway (27L), CONF ("conf one plus f" 1+F, "conf two", "conf three"), FLEX temperature ("flex five eight",
 * or TOGA), V1/VR/V2, initial altitude, transition altitude, packs. Arrival: approach type, runway, minimums, CONF
 * ("conf three", "conf full"), autobrake (low, medium, max), VAPP, go-around altitude, last flight.
 */
domain::BriefingValues parseSpokenBriefing(domain::BriefingKind kind, std::string_view transcript);

}  // namespace vc::a32x
