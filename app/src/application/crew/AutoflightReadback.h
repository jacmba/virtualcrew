#pragma once

#include <vector>

#include "domain/Autoflight.h"
#include "domain/Phrases.h"

namespace vc::app::crew {

/**
 * The phrases of the pilot monitoring that read back an order of the pilot flying once it is set, language independent
 * (the voice of each language has the same phrase ids): "Heading two seven zero set", "Altitude five thousand set",
 * "Flight level one two zero set", "Speed two five zero set", "Mach point seven eight set", "Vertical speed minus one
 * thousand set", "L nav set", "Autopilot engaged". The numbers use the number phrases of the catalogue, so the Spanish
 * voice says "Rumbo dos siete cero fijado".
 */
[[nodiscard]] std::vector<domain::PhraseId> autoflightReadback(const domain::AutoflightOrder& order);

/** The utterances of the pilot monitoring for the readback, the gestures of the order starting with the first one */
[[nodiscard]] domain::Utterances autoflightReadbackSpeech(const domain::AutoflightOrder& order,
                                                          domain::Gestures gestures);

/** The order as the log and the panel write it: "heading 270", "altitude 5000 ft", "FL120", "mach .78", "L NAV" */
[[nodiscard]] std::string describeAutoflight(const domain::AutoflightOrder& order);

}  // namespace vc::app::crew
