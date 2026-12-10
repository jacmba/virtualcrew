#include "Phrases.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>

namespace vc::domain::phrases {

namespace {

constexpr std::array<std::string_view, 10> DIGITS = {"numZero", "numOne", "numTwo",   "numThree", "numFour",
                                                     "numFive", "numSix", "numSeven", "numEight", "numNine"};

/** One phrase per hundred ("one hundred".."nine hundred"): in Spanish they are irregular (quinientos, setecientos) */
constexpr std::array<std::string_view, 9> HUNDREDS = {"numHundreds1", "numHundreds2", "numHundreds3",
                                                      "numHundreds4", "numHundreds5", "numHundreds6",
                                                      "numHundreds7", "numHundreds8", "numHundreds9"};

/** Pause between the parts of a composed sentence, in milliseconds */
constexpr int CHAINED_PAUSE_MS = 40;

std::string normalised(std::string_view text) {
    std::string result;
    for (const char c : text) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            result.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
    }
    return result;
}

bool allDigits(std::string_view text) {
    return !text.empty() &&
           std::all_of(text.begin(), text.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

void append(std::vector<PhraseId>& target, const std::vector<PhraseId>& parts) {
    target.insert(target.end(), parts.begin(), parts.end());
}

}  // namespace

std::vector<PhraseId> digits(std::string_view text) {
    std::vector<PhraseId> result;
    for (const char c : text) {
        if (c >= '0' && c <= '9') {
            result.emplace_back(DIGITS[static_cast<std::size_t>(c - '0')]);
        }
    }
    return result;
}

PhraseId digit(int value) {
    return PhraseId(DIGITS[static_cast<std::size_t>(std::clamp(value, 0, 9))]);
}

PhraseId letter(char value) {
    const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(value)));
    if (upper < 'A' || upper > 'Z') {
        return {};
    }
    return std::string("alpha") + upper;
}

std::vector<PhraseId> number(double value) {
    const long n = std::lround(std::abs(value));
    std::vector<PhraseId> result;
    if (n >= 1000 && n % 100 == 0) {
        append(result, digits(std::to_string(n / 1000)));
        result.emplace_back("numThousand");
        if (const long hundreds = (n % 1000) / 100; hundreds > 0) {
            result.emplace_back(HUNDREDS[static_cast<std::size_t>(hundreds - 1)]);
        }
        return result;
    }
    if (n >= 100 && n < 1000 && n % 100 == 0) {
        return {PhraseId(HUNDREDS[static_cast<std::size_t>(n / 100 - 1)])};
    }
    return digits(std::to_string(n));
}

std::vector<PhraseId> altitude(std::string_view text) {
    std::string value = normalised(text);
    if (value.starts_with("FL") && value.size() >= 4 && value.size() <= 5 && allDigits(value.substr(2))) {
        std::vector<PhraseId> result{"numFlightLevel"};
        append(result, digits(value.substr(2)));
        return result;
    }
    if (value.ends_with("FT")) {
        value.resize(value.size() - 2);
    }
    if (value.size() >= 3 && value.size() <= 5 && allDigits(value)) {
        auto result = number(std::stod(value));
        result.emplace_back("numFeet");
        return result;
    }
    return {};
}

std::vector<PhraseId> runway(std::string_view text) {
    std::string value = normalised(text);
    for (const std::string_view prefix : {"RWY", "RW"}) {
        if (value.starts_with(prefix)) {
            value = value.substr(prefix.size());
            break;
        }
    }
    std::string side;
    if (!value.empty() && (value.back() == 'L' || value.back() == 'R' || value.back() == 'C')) {
        side = value.back();
        value.pop_back();
    }
    if (value.empty() || value.size() > 2 || !allDigits(value)) {
        return {};
    }
    if (value.size() == 1) {
        value.insert(value.begin(), '0');
    }
    auto result = digits(value);
    if (side == "L") result.emplace_back("rwyLeft");
    if (side == "R") result.emplace_back("rwyRight");
    if (side == "C") result.emplace_back("rwyCenter");
    return result;
}

std::vector<PhraseId> frequency(std::string_view text) {
    const std::string value = normalised(text);
    const auto separator = value.find_first_of(".,");
    if (separator != 3 || !allDigits(value.substr(0, 3)) || value.size() <= 4 || value.size() > 7 ||
        !allDigits(value.substr(4))) {
        return {};
    }
    std::string decimals = value.substr(4);
    while (decimals.size() > 1 && decimals.back() == '0') {
        decimals.pop_back();
    }
    auto result = digits(value.substr(0, 3));
    result.emplace_back("numDecimal");
    append(result, digits(decimals));
    return result;
}

std::vector<PhraseId> spelled(std::string_view text) {
    std::vector<PhraseId> result;
    for (const char c : text) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            result.push_back(digit(c - '0'));
        } else if (auto word = letter(c); !word.empty()) {
            result.push_back(std::move(word));
        }
    }
    return result;
}

Utterances say(CrewRole role, const std::vector<PhraseId>& parts) {
    Utterances result;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        Utterance utterance{role, parts[i], std::nullopt, {}};
        if (i + 1 < parts.size()) {
            utterance.pauseAfterMs = CHAINED_PAUSE_MS;
        }
        result.push_back(std::move(utterance));
    }
    return result;
}

}  // namespace vc::domain::phrases
