#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace vc::app {

/**
 * Words as the recognizer sees them: lowercase letters and digits and apostrophes, one space between words, nothing
 * else ("Clear on the left." -> "clear on the left", "Line-up" -> "line up"). Text is UTF-8: the accented letters of
 * Latin-1 stay (lowercase) as the Spanish model writes them ("¿Preparado para el briefing de aproximación?" ->
 * "preparado para el briefing de aproximación"), the inverted question mark and the other signs are separators.
 */
[[nodiscard]] std::string normalizeSpeech(std::string_view text);

/** How many forms of a phrase are accepted at most (the grammar of the recognizer must stay small) */
inline constexpr std::size_t MAX_SPOKEN_VARIANTS = 6;

/**
 * The forms in which a captain naturally says a phrase whose numbers are read digit by digit, normalized (see
 * normalizeSpeech). The phrase itself comes first, then the others, at most `maxVariants` in all:
 *  - two digits: "three zero" -> "thirty", "one five" -> "fifteen";
 *  - three digits: "one four five" -> "one forty five", "one hundred forty five", "one hundred and forty five"
 *    ("one zero five" -> "one oh five" too, "two zero zero" -> "two hundred");
 *  - four digits: "one zero one three" -> "ten thirteen", "one zero zero zero" -> "one thousand";
 *  - digits before "thousand": "one two thousand four hundred" -> "twelve thousand four hundred".
 * "niner" is also accepted as "nine". A number with a leading zero ("zero five") and the digits next to "decimal" are
 * left as they are. Several numbers in a phrase combine, the forms with the fewest changes first.
 */
[[nodiscard]] std::vector<std::string> spokenVariants(std::string_view text,
                                                      std::size_t maxVariants = MAX_SPOKEN_VARIANTS);

/**
 * The same for the digit words of a language ("en", "es"; any other is English). Spanish: "tres cero" -> "treinta",
 * "uno cero uno tres" -> "diez trece", "uno cero cero cero" -> "mil"; the other forms of English (hundreds, "oh") do
 * not apply: the callouts and the numbers of the Spanish crew are the ones above.
 */
[[nodiscard]] std::vector<std::string> spokenVariants(std::string_view text, std::string_view language,
                                                      std::size_t maxVariants = MAX_SPOKEN_VARIANTS);

}  // namespace vc::app
