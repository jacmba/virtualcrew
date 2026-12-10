#include "application/voice/SpokenNumbersEs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>

namespace vc::app {

namespace {

using Words = std::vector<std::string>;

enum class Kind { None, Zero, Unit, Teen, Ten, Hundred, Thousand };

struct Atom {
    Kind kind = Kind::None;
    int value = 0;
};

const std::map<std::string, Atom>& atoms() {
    static const std::map<std::string, Atom> map = [] {
        std::map<std::string, Atom> m;
        m["cero"] = {Kind::Zero, 0};
        const std::pair<const char*, int> units[] = {{"un", 1},   {"uno", 1},    {"una", 1},  {"dos", 2},  {"tres", 3},
                                                     {"cuatro", 4}, {"cinco", 5}, {"seis", 6}, {"siete", 7}, {"ocho", 8},
                                                     {"nueve", 9}};
        for (const auto& [word, value] : units) {
            m[word] = {Kind::Unit, value};
        }
        // 21 to 29 are single words: they behave like the teens (nothing may precede them in the group)
        const std::pair<const char*, int> teens[] = {
            {"diez", 10},      {"once", 11},         {"doce", 12},         {"trece", 13},        {"catorce", 14},
            {"quince", 15},    {"dieciseis", 16},    {"diecisiete", 17},   {"dieciocho", 18},    {"diecinueve", 19},
            {"veintiuno", 21}, {"veintiun", 21},     {"veintiuna", 21},    {"veintidos", 22},    {"veintitres", 23},
            {"veinticuatro", 24}, {"veinticinco", 25}, {"veintiseis", 26}, {"veintisiete", 27}, {"veintiocho", 28},
            {"veintinueve", 29}};
        for (const auto& [word, value] : teens) {
            m[word] = {Kind::Teen, value};
        }
        const std::pair<const char*, int> tens[] = {{"veinte", 20},  {"treinta", 30}, {"cuarenta", 40},
                                                    {"cincuenta", 50}, {"sesenta", 60}, {"setenta", 70},
                                                    {"ochenta", 80},  {"noventa", 90}};
        for (const auto& [word, value] : tens) {
            m[word] = {Kind::Ten, value};
        }
        m["cien"] = {Kind::Hundred, 100};
        m["ciento"] = {Kind::Hundred, 100};
        const std::pair<const char*, int> hundreds[] = {{"doscientos", 200},   {"trescientos", 300},
                                                        {"cuatrocientos", 400}, {"quinientos", 500},
                                                        {"seiscientos", 600},   {"setecientos", 700},
                                                        {"ochocientos", 800},   {"novecientos", 900}};
        for (const auto& [word, value] : hundreds) {
            m[word] = {Kind::Hundred, value};
            const std::string masculine = word;
            const std::string feminine = masculine.substr(0, masculine.size() - 2) + "as";
            m[feminine] = {Kind::Hundred, value};
        }
        m["mil"] = {Kind::Thousand, 1000};
        return m;
    }();
    return map;
}

Atom atom(const std::string& word) {
    const auto found = atoms().find(word);
    return found == atoms().end() ? Atom{} : found->second;
}

bool allDigits(const std::string& word) {
    return !word.empty() && word.size() <= 5 &&
           std::all_of(word.begin(), word.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

/** "ciento cuarenta y cinco", "cinco mil quinientos", "mil trece": only readings that use a scale word */
std::optional<SpokenNumber> scaled(const Words& words, std::size_t position) {
    long total = 0;
    long group = 0;
    bool usedScale = false;
    bool usedThousand = false;
    std::size_t i = position;
    std::size_t end = position;
    while (i < words.size()) {
        const std::string& word = words[i];
        if (word == "y") {
            // "treinta y cinco": only between a tens word and a unit
            if (group % 100 >= 20 && group % 10 == 0 && i + 1 < words.size() &&
                atom(words[i + 1]).kind == Kind::Unit) {
                ++i;
                continue;
            }
            break;
        }
        const Atom a = atom(word);
        if (a.kind == Kind::Unit) {
            // units follow a round group or a tens word, never another unit ("cinco" "cinco")
            if (group % 100 != 0 && !(group % 100 >= 20 && group % 10 == 0)) {
                break;
            }
            group += a.value;
        } else if (a.kind == Kind::Teen) {
            if (group % 100 != 0) {
                break;
            }
            group += a.value;
        } else if (a.kind == Kind::Ten) {
            if (group % 100 != 0) {
                break;
            }
            group += a.value;
        } else if (a.kind == Kind::Hundred) {
            if (group != 0) {
                break;
            }
            group = a.value;
            usedScale = true;
        } else if (a.kind == Kind::Thousand) {
            if (usedThousand) {
                break;
            }
            if (group == 0) {
                if (total != 0) {
                    break;
                }
                total = 1000;  // "mil", "mil trece"
            } else if (group >= 1 && group <= 99) {
                total = group * 1000;
                group = 0;
            } else {
                break;
            }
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

/** Digits and pairs: "uno cuatro cinco", "uno cuarenta y cinco", "veintisiete", "diez trece" */
std::optional<SpokenNumber> concatenated(const Words& words, std::size_t position, std::size_t maxDigits) {
    std::string digits;
    std::size_t i = position;
    while (i < words.size()) {
        const std::string& word = words[i];
        const Atom a = atom(word);
        std::string piece;
        std::size_t consumed = 1;
        if (a.kind == Kind::Zero || a.kind == Kind::Unit || a.kind == Kind::Teen) {
            piece = std::to_string(a.value);
        } else if (a.kind == Kind::Ten) {
            int value = a.value;
            std::size_t next = i + 1;
            if (next + 1 < words.size() && words[next] == "y" && atom(words[next + 1]).kind == Kind::Unit) {
                ++next;
            }
            if (next < words.size()) {
                const Atom unit = atom(words[next]);
                if (unit.kind == Kind::Unit) {
                    value += unit.value;
                    consumed = next + 1 - i;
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
    // "uno cero mil", "uno dos mil quinientos": the digits are thousands
    if (i < words.size() && words[i] == "mil" && number.value >= 1 && number.value <= 99 && digits.size() <= 2) {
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

/** The letter of an accented UTF-8 sequence (C3 xx) without its accent, 0 if it is not one we know */
char unaccent(unsigned char second) {
    switch (second) {
        case 0xA1: case 0x81: return 'a';
        case 0xA9: case 0x89: return 'e';
        case 0xAD: case 0x8D: return 'i';
        case 0xB3: case 0x93: return 'o';
        case 0xBA: case 0x9A: case 0xBC: case 0x9C: return 'u';
        case 0xB1: case 0x91: return 'n';
        default: return 0;
    }
}

}  // namespace

std::vector<std::string> spokenWordsEs(std::string_view text) {
    std::vector<std::string> words;
    std::string current;
    const auto flush = [&] {
        if (!current.empty()) {
            words.push_back(std::move(current));
            current.clear();
        }
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto byte = static_cast<unsigned char>(text[i]);
        if (byte == 0xC3 && i + 1 < text.size()) {
            if (const char letter = unaccent(static_cast<unsigned char>(text[i + 1])); letter != 0) {
                current += letter;
                ++i;
                continue;
            }
        }
        if (byte < 0x80 && (std::isalnum(byte) != 0 || text[i] == '\'')) {
            current += static_cast<char>(std::tolower(byte));
        } else {
            flush();
        }
    }
    flush();
    return words;
}

bool isSpokenScaleWordEs(const std::string& word) {
    const Kind kind = atom(word).kind;
    return kind == Kind::Hundred || kind == Kind::Thousand;
}

std::optional<SpokenNumber> parseSpokenNumberEs(const Words& words, std::size_t position, std::size_t maxDigits) {
    if (position >= words.size()) {
        return std::nullopt;
    }
    // a scale word says how the number is meant ("ciento cuarenta y dos", "cinco mil"); without one the words are digits
    if (auto number = scaled(words, position); number && number->digits.size() <= maxDigits && number->value <= 99999) {
        return number;
    }
    return concatenated(words, position, maxDigits);
}

std::optional<SpokenAltitude> parseSpokenAltitudeEs(const Words& words, std::size_t position) {
    if (position >= words.size()) {
        return std::nullopt;
    }
    std::size_t start = position;
    bool flightLevel = false;
    if (words[position] == "nivel") {
        flightLevel = true;
        start = position + 1;
        if (start + 1 < words.size() && words[start] == "de" && words[start + 1] == "vuelo") {
            start += 2;
        }
    } else if (words[position] == "fl") {
        flightLevel = true;
        start = position + 1;
    } else if (words[position] == "efe" && position + 1 < words.size() && words[position + 1] == "ele") {
        flightLevel = true;
        start = position + 2;
    }
    if (flightLevel) {
        const auto number = parseSpokenNumberEs(words, start, 3);
        if (!number || number->value < 10 || number->value > 600) {
            return std::nullopt;
        }
        char text[8];
        std::snprintf(text, sizeof text, "FL%03ld", number->value);
        return SpokenAltitude{text, number->value * 100, true, start - position + number->words};
    }
    const auto number = parseSpokenNumberEs(words, position, 5);
    if (!number || number->value < 100 || number->value > 60000) {
        return std::nullopt;
    }
    SpokenAltitude altitude{std::to_string(number->value), number->value, false, number->words};
    if (position + altitude.words < words.size()) {
        const std::string& unit = words[position + altitude.words];
        if (unit == "pies" || unit == "pie" || unit == "feet" || unit == "ft") {
            ++altitude.words;
        }
    }
    return altitude;
}

std::optional<SpokenDecimal> parseSpokenDecimalEs(const Words& words, std::size_t position,
                                                  std::size_t maxIntegerDigits) {
    const auto integer = parseSpokenNumberEs(words, position, maxIntegerDigits);
    if (!integer) {
        return std::nullopt;
    }
    SpokenDecimal decimal{static_cast<double>(integer->value), integer->words};
    std::size_t i = position + integer->words;
    if (i + 1 >= words.size() || (words[i] != "coma" && words[i] != "punto")) {
        return decimal;
    }
    double scale = 0.1;
    double fraction = 0;
    std::size_t j = i + 1;
    for (; j < words.size() && j < i + 7; ++j) {
        const Atom a = atom(words[j]);
        int digit = -1;
        if (a.kind == Kind::Zero || a.kind == Kind::Unit) {
            digit = a.value;
        } else if (words[j].size() == 1 && std::isdigit(static_cast<unsigned char>(words[j][0])) != 0) {
            digit = words[j][0] - '0';
        }
        if (digit < 0) {
            break;
        }
        fraction += digit * scale;
        scale /= 10;
    }
    if (j == i + 1) {
        return decimal;  // "coma" without digits: the integer part only
    }
    decimal.value += fraction;
    decimal.words = j - position;
    return decimal;
}

}  // namespace vc::app
