#pragma once

#include <string_view>

#include "domain/Sop.h"

namespace vc::b38m {

/**
 * The Spanish counterpart of parseSpokenBriefing: what the captain said in a briefing, as the values of the briefing
 * form (same field keys and value formats as the English parser). `transcript` is the text the Spanish speech
 * recognizer heard (accents optional). The captain may say the V-speeds, the flaps or the autobrake the English way
 * ("vi uan", "be uno", "otobreik"): the usual manglings of the Spanish model are understood.
 */
domain::BriefingValues parseSpokenBriefingEs(domain::BriefingKind kind, std::string_view transcript);

}  // namespace vc::b38m
