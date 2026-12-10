#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vc::app {

/**
 * The words of what the recognizer heard in free dictation: lowercase, punctuation and hyphens separate the words
 * ("twenty-seven" -> "twenty", "seven"), "niner" is "nine" and "oh" is "zero".
 */
[[nodiscard]] std::vector<std::string> spokenWords(std::string_view text);

/** A number found in the words of a transcript */
struct SpokenNumber {
    long value = 0;
    /** How many words it takes */
    std::size_t words = 0;
    /** The digits as they were said, e.g. "09" for "zero niner" (the value alone loses the zero) */
    std::string digits;
};

/**
 * The number that starts at `position`, in the ways pilots say it:
 *  - digit by digit: "one four five", "zero niner", "one zero one three";
 *  - in pairs: "one forty five", "twenty seven", "ten thirteen";
 *  - with scales: "a hundred and forty five", "five thousand five hundred", "fifteen hundred", "one zero thousand".
 * Digit tokens ("27") count too. At most `maxDigits` digits are taken (a runway has two, a speed three); the longest
 * reading that fits wins. Nothing if no number starts there.
 */
[[nodiscard]] std::optional<SpokenNumber> parseSpokenNumber(const std::vector<std::string>& words, std::size_t position,
                                                            std::size_t maxDigits = 6);

/** An altitude as the briefing form writes it */
struct SpokenAltitude {
    /** Feet as digits ("5000") or a flight level with three digits ("FL070", "FL350") */
    std::string text;
    long feet = 0;
    bool flightLevel = false;
    std::size_t words = 0;
};

/**
 * The altitude that starts at `position`: thousands of feet ("five thousand", "five thousand five hundred", "fifteen
 * hundred", "five zero zero zero feet") or a flight level ("flight level seven zero", "flight level seventy",
 * "flight level three fifty", "fl three five zero"). Feet from 100 to 60000, flight levels from 10 to 600.
 */
[[nodiscard]] std::optional<SpokenAltitude> parseSpokenAltitude(const std::vector<std::string>& words,
                                                                std::size_t position);

}  // namespace vc::app
