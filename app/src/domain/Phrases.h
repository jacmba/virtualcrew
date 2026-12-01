#pragma once

#include <string_view>
#include <vector>

#include "Utterance.h"

namespace vc::domain {

/**
 * Composition of numbers, runways, altitudes, frequencies and letters from the phrases of the catalogue
 * (voices/phrases.json), with the radiotelephony words: "numOne", "numThousand", "rwyLeft", "alphaB", ...
 */
namespace phrases {

/** Each digit of the text, e.g. "145" → one four five */
std::vector<PhraseId> digits(std::string_view text);
PhraseId digit(int value);
/** A letter of the phonetic alphabet, empty if not a letter */
PhraseId letter(char value);
/** Thousands and hundreds as words (5000 → five thousand, 2500 → two thousand five hundred), digits otherwise */
std::vector<PhraseId> number(double value);
/** "FL120" → flight level one two zero, "5000" / "5000FT" → five thousand feet; empty if not understood */
std::vector<PhraseId> altitude(std::string_view text);
/** "27L" / "RWY 09" → two seven left / zero nine; empty if not understood */
std::vector<PhraseId> runway(std::string_view text);
/** "118.705" → one one eight decimal seven zero five; empty if not understood */
std::vector<PhraseId> frequency(std::string_view text);
/** Letters and digits one by one, e.g. a SID "LOWW1A" or a squawk */
std::vector<PhraseId> spelled(std::string_view text);

/** Utterances of a role for the phrases, the parts of the sentence chained with a short pause */
Utterances say(CrewRole role, const std::vector<PhraseId>& parts);

}  // namespace phrases

}  // namespace vc::domain
