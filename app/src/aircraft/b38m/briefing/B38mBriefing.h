#pragma once

#include <vector>

#include "application/AircraftModule.h"
#include "domain/Sop.h"

namespace vc::b38m {

/** Fields of the takeoff and approach briefings, with the defaults of the FMC when available */
std::vector<app::BriefingField> briefingFields(domain::BriefingKind kind, const domain::VariableReader& aircraft);

/**
 * The briefing said by the pilot flying: "Ready for the departure briefing?" ... "Go ahead", the briefing items with the
 * values spoken in radiotelephony words, free text items confirmed with a generic phrase, "Any questions?" ...
 * "No questions".
 */
domain::Utterances briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values);

}  // namespace vc::b38m
