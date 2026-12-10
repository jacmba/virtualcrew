#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "application/voice/SpokenNumbers.h"

namespace vc::app {

/**
 * The words of what the Spanish recognizer heard: lowercase, accents removed ("veintiséis" -> "veintiseis", "ñ" ->
 * "n"), punctuation and hyphens separate the words. Accepts UTF-8 text with or without accents.
 */
[[nodiscard]] std::vector<std::string> spokenWordsEs(std::string_view text);

/** "cien", "ciento", "doscientos" ... "novecientos" (also feminine) and "mil": the words that say how a number is meant */
[[nodiscard]] bool isSpokenScaleWordEs(const std::string& word);

/**
 * The number that starts at `position`, in the ways Spanish pilots say it (same rules as parseSpokenNumber):
 *  - digit by digit: "uno cuatro cinco", "uno cero uno tres", "cero nueve";
 *  - in pairs: "uno cuarenta y cinco", "veintisiete", "diez trece", "tres cincuenta";
 *  - with scales: "ciento cuarenta y cinco", "doscientos", "cinco mil quinientos", "treinta y cinco mil", "mil trece";
 *  - aviation thousands: "uno dos mil" is 12000, "uno cero mil quinientos" is 10500.
 * Up to 99,999. Digit tokens ("27") count too. At most `maxDigits` digits are taken; a scale word decides for the
 * composed reading ("ciento cuarenta y dos" is 142, "uno cuatro dos" is 142 as well, digit by digit).
 */
[[nodiscard]] std::optional<SpokenNumber> parseSpokenNumberEs(const std::vector<std::string>& words,
                                                              std::size_t position, std::size_t maxDigits = 6);

/**
 * An altitude as the briefing form writes it: feet ("cinco mil pies", "mil quinientos") or a flight level ("nivel de
 * vuelo siete cero", "nivel de vuelo setenta", "nivel tres cinco cero", "fl trescientos cincuenta").
 */
[[nodiscard]] std::optional<SpokenAltitude> parseSpokenAltitudeEs(const std::vector<std::string>& words,
                                                                  std::size_t position);

/** A number with an optional decimal part: "uno cero uno tres coma dos", "treinta coma cinco" */
struct SpokenDecimal {
    double value = 0;
    std::size_t words = 0;
};

[[nodiscard]] std::optional<SpokenDecimal> parseSpokenDecimalEs(const std::vector<std::string>& words,
                                                                std::size_t position, std::size_t maxIntegerDigits = 5);

}  // namespace vc::app
