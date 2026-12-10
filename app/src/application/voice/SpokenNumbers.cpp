#include "application/voice/SpokenNumbers.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>

namespace vc::app {

namespace {

using Words = std::vector<std::string>;

const std::map<std::string, int>& ones() {
    static const std::map<std::string, int> map = {{"zero", 0}, {"one", 1}, {"two", 2},   {"three", 3}, {"four", 4},
                                                   {"five", 5}, {"six", 6}, {"seven", 7}, {"eight", 8}, {"nine", 9}};
    return map;
}

const std::map<std::string, int>& teens() {
    static const std::map<std::string, int> map = {{"ten", 10},     {"eleven", 11},    {"twelve", 12},
                                                   {"thirteen", 13}, {"fourteen", 14}, {"fifteen", 15},
                                                   {"sixteen", 16}, {"seventeen", 17}, {"eighteen", 18},
                                                   {"nineteen", 19}};
    return map;
}

const std::map<std::string, int>& tens() {
    static const std::map<std::string, int> map = {{"twenty", 20}, {"thirty", 30}, {"forty", 40},   {"fifty", 50},
                                                   {"sixty", 60},  {"seventy", 70}, {"eighty", 80}, {"ninety", 90}};
    return map;
}

bool allDigits(const std::string& word) {
    return !word.empty() && word.size() <= 5 &&
           std::all_of(word.begin(), word.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

bool isNumberWord(const std::string& word) {
    return ones().count(word) != 0 || teens().count(word) != 0 || tens().count(word) != 0 || allDigits(word) ||
           word == "hundred" || word == "thousand";
}

/** "a hundred and forty five", "five thousand five hundred", "fifteen hundred": only readings that use a scale word */
std::optional<SpokenNumber> scaled(const Words& words, std::size_t position) {
    long total = 0;
    long group = 0;
    bool usedScale = false;
    bool usedThousand = false;
    std::size_t i = position;
    std::size_t end = position;
    while (i < words.size()) {
        const std::string& word = words[i];
        if (word == "and") {
            if (usedScale && i + 1 < words.size() && isNumberWord(words[i + 1]) && words[i + 1] != "hundred" &&
                words[i + 1] != "thousand") {
                ++i;
                continue;
            }
            break;
        }
        if (word == "a") {
            if (group == 0 && total == 0 && i + 1 < words.size() &&
                (words[i + 1] == "hundred" || words[i + 1] == "thousand")) {
                group = 1;
                ++i;
                continue;
            }
            break;
        }
        const auto one = ones().find(word);
        const auto teen = teens().find(word);
        const auto ten = tens().find(word);
        if (one != ones().end() && one->second > 0) {
            // units follow a round group or a tens word, never another unit ("five" "five")
            if (group % 100 != 0 && !(group % 100 >= 20 && group % 10 == 0)) {
                break;
            }
            group += one->second;
        } else if (teen != teens().end()) {
            if (group % 100 != 0) {
                break;
            }
            group += teen->second;
        } else if (ten != tens().end()) {
            if (group % 100 != 0) {
                break;
            }
            group += ten->second;
        } else if (word == "hundred") {
            if (group < 1 || group > 99) {
                break;
            }
            group *= 100;
            usedScale = true;
        } else if (word == "thousand") {
            if (usedThousand || group < 1 || group > 999) {
                break;
            }
            total += group * 1000;
            group = 0;
            usedThousand = true;
            usedScale = true;
        } else {
            break;
        }
        ++i;
        end = i;
    }
    if (!usedScale || end == position) {
        return std::nullopt;
    }
    SpokenNumber number;
    number.value = total + group;
    number.words = end - position;
    number.digits = std::to_string(number.value);
    return number;
}

/** Digits and pairs: "one four five", "one forty five", "twenty seven", "ten thirteen" */
std::optional<SpokenNumber> concatenated(const Words& words, std::size_t position, std::size_t maxDigits) {
    std::string digits;
    std::size_t i = position;
    while (i < words.size()) {
        const std::string& word = words[i];
        std::string piece;
        std::size_t consumed = 1;
        if (const auto one = ones().find(word); one != ones().end()) {
            piece = std::to_string(one->second);
        } else if (const auto teen = teens().find(word); teen != teens().end()) {
            piece = std::to_string(teen->second);
        } else if (const auto ten = tens().find(word); ten != tens().end()) {
            int value = ten->second;
            if (i + 1 < words.size()) {
                const auto unit = ones().find(words[i + 1]);
                if (unit != ones().end() && unit->second > 0) {
                    value += unit->second;
                    consumed = 2;
                }
            }
            piece = std::to_string(value);
        } else if (allDigits(word)) {
            piece = word;
        } else {
            break;
        }
        if (digits.size() + piece.size() > maxDigits) {
            break;
        }
        digits += piece;
        i += consumed;
    }
    if (digits.empty()) {
        return std::nullopt;
    }
    SpokenNumber number;
    number.value = std::stol(digits);
    number.words = i - position;
    number.digits = digits;
    // "one zero thousand", "one two thousand five hundred": the digits are thousands
    if (i < words.size() && words[i] == "thousand" && number.value >= 1 && number.value <= 99 &&
        digits.size() <= 2) {
        number.value *= 1000;
        ++number.words;
        number.digits = std::to_string(number.value);
        if (const auto rest = scaled(words, i + 1); rest && rest->value < 1000) {
            number.value += rest->value;
            number.words += rest->words;
            number.digits = std::to_string(number.value);
        }
    }
    return number;
}

}  // namespace

std::vector<std::string> spokenWords(std::string_view text) {
    std::vector<std::string> words;
    std::string current;
    const auto flush = [&] {
        if (current.empty()) {
            return;
        }
        if (current == "niner") {
            current = "nine";
        } else if (current == "oh") {
            current = "zero";
        }
        words.push_back(std::move(current));
        current.clear();
    };
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) != 0 || c == '\'') {
            current += static_cast<char>(std::tolower(byte));
        } else {
            flush();
        }
    }
    flush();
    return words;
}

std::optional<SpokenNumber> parseSpokenNumber(const Words& words, std::size_t position, std::size_t maxDigits) {
    if (position >= words.size()) {
        return std::nullopt;
    }
    // a scale word says how the number is meant ("one hundred", "fifteen hundred"); without one the words are digits
    if (auto number = scaled(words, position); number && number->digits.size() <= maxDigits) {
        return number;
    }
    return concatenated(words, position, maxDigits);
}

std::optional<SpokenAltitude> parseSpokenAltitude(const Words& words, std::size_t position) {
    if (position >= words.size()) {
        return std::nullopt;
    }
    const bool longForm = words[position] == "flight" && position + 1 < words.size() && words[position + 1] == "level";
    if (longForm || words[position] == "fl") {
        const std::size_t start = position + (longForm ? 2 : 1);
        const auto number = parseSpokenNumber(words, start, 3);
        if (!number || number->value < 10 || number->value > 600) {
            return std::nullopt;
        }
        char text[8];
        std::snprintf(text, sizeof text, "FL%03ld", number->value);
        return SpokenAltitude{text, number->value * 100, true, start - position + number->words};
    }
    const auto number = parseSpokenNumber(words, position, 5);
    if (!number || number->value < 100 || number->value > 60000) {
        return std::nullopt;
    }
    SpokenAltitude altitude{std::to_string(number->value), number->value, false, number->words};
    if (position + altitude.words < words.size()) {
        const std::string& unit = words[position + altitude.words];
        if (unit == "feet" || unit == "foot" || unit == "ft") {
            ++altitude.words;
        }
    }
    return altitude;
}

}  // namespace vc::app
