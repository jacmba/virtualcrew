#include "application/voice/SpeechText.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace vc::app {

namespace {

/** The number words of a language, to read a run of digits and to write the other ways to say it */
struct Lexicon {
    bool english = true;
    std::array<std::string_view, 10> digits;
    /** 10..19 */
    std::array<std::string_view, 10> teens;
    /** 20, 30 .. 90 at the index of the tens digit */
    std::array<std::string_view, 10> tens;
    /** "thousand" / "mil" */
    std::string_view thousand;
};

constexpr Lexicon ENGLISH = {true,
                             {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"},
                             {"ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen",
                              "eighteen", "nineteen"},
                             {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"},
                             "thousand"};

// Spanish: the accents are kept, as the Spanish model writes the words ("dieciséis", "veintidós")
constexpr Lexicon SPANISH = {false,
                             {"cero", "uno", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve"},
                             {"diez", "once", "doce", "trece", "catorce", "quince", "dieciséis", "diecisiete",
                              "dieciocho", "diecinueve"},
                             {"", "", "veinte", "treinta", "cuarenta", "cincuenta", "sesenta", "setenta", "ochenta",
                              "noventa"},
                             "mil"};

const Lexicon& lexiconOf(std::string_view language) {
    return language == "es" ? SPANISH : ENGLISH;
}

/** The digit a word stands for ("niner" is the spelling of the voices), -1 if it is not a digit */
int digitOf(const Lexicon& lexicon, std::string_view word) {
    if (lexicon.english && word == "niner") {
        return 9;
    }
    for (std::size_t i = 0; i < lexicon.digits.size(); ++i) {
        if (word == lexicon.digits[i]) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

/** 10..99 as said: "thirty", "twenty seven", "veintidós", "treinta y siete" */
std::string cardinal(const Lexicon& lexicon, int value) {
    if (value < 20) {
        return std::string(lexicon.teens[static_cast<std::size_t>(value - 10)]);
    }
    if (!lexicon.english && value < 30) {
        // veintiuno, veintidós ...: one word, with the accent the Spanish model writes
        static constexpr std::array<std::string_view, 10> VEINTI = {
            "veinte",    "veintiuno",   "veintidós", "veintitrés", "veinticuatro",
            "veinticinco", "veintiséis", "veintisiete", "veintiocho", "veintinueve"};
        return std::string(VEINTI[static_cast<std::size_t>(value - 20)]);
    }
    std::string text(lexicon.tens[static_cast<std::size_t>(value / 10)]);
    if (value % 10 != 0) {
        text += lexicon.english ? " " : " y ";
        text += lexicon.digits[static_cast<std::size_t>(value % 10)];
    }
    return text;
}

std::string word(const Lexicon& lexicon, int digit) {
    return std::string(lexicon.digits[static_cast<std::size_t>(digit)]);
}

/** The other ways to say a run of digits (the digits one by one are the original, not repeated here) */
std::vector<std::string> formsOfRun(const Lexicon& lexicon, const std::vector<int>& d, bool beforeThousand) {
    std::vector<std::string> forms;
    if (d.front() == 0) {
        return forms;  // "zero five": a code or a runway, not a quantity
    }
    if (!lexicon.english) {
        // Spanish pilots say the pairs ("treinta", "diez trece") and "mil"; the callouts of the crew already do
        if (d.size() == 2) {
            forms.push_back(cardinal(lexicon, d[0] * 10 + d[1]));
        } else if (d.size() == 4 && !beforeThousand) {
            if (const int low = d[2] * 10 + d[3]; low == 0 && d[1] == 0) {
                forms.push_back(d[0] == 1 ? std::string(lexicon.thousand)
                                          : word(lexicon, d[0]) + " " + std::string(lexicon.thousand));
            } else if (low >= 10) {
                forms.push_back(cardinal(lexicon, d[0] * 10 + d[1]) + " " + cardinal(lexicon, low));
            }
        }
        return forms;
    }
    const auto w = [&lexicon](int digit) { return word(lexicon, digit); };
    const auto pair = [&lexicon](int value) { return cardinal(lexicon, value); };
    switch (d.size()) {
        case 2:
            forms.push_back(pair(d[0] * 10 + d[1]));
            break;
        case 3:
            if (beforeThousand) {
                break;
            } else if (const int rest = d[1] * 10 + d[2]; rest == 0) {
                forms.push_back(w(d[0]) + " hundred");
            } else if (d[1] == 0) {
                forms.push_back(w(d[0]) + " oh " + w(d[2]));
                forms.push_back(w(d[0]) + " hundred " + w(d[2]));
                forms.push_back(w(d[0]) + " hundred and " + w(d[2]));
            } else {
                forms.push_back(w(d[0]) + " " + pair(rest));
                forms.push_back(w(d[0]) + " hundred " + pair(rest));
                forms.push_back(w(d[0]) + " hundred and " + pair(rest));
            }
            break;
        case 4:
            if (beforeThousand) {
                break;
            } else if (const int low = d[2] * 10 + d[3]; low == 0 && d[1] == 0) {
                forms.push_back(w(d[0]) + " thousand");
            } else if (low == 0) {
                forms.push_back(pair(d[0] * 10 + d[1]) + " hundred");
            } else if (low < 10) {
                forms.push_back(pair(d[0] * 10 + d[1]) + " oh " + w(d[3]));
            } else {
                forms.push_back(pair(d[0] * 10 + d[1]) + " " + pair(low));
            }
            break;
        default: break;
    }
    return forms;
}

std::vector<std::string> split(std::string_view text) {
    std::vector<std::string> words;
    std::size_t start = 0;
    while (start < text.size()) {
        auto end = text.find(' ', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        words.emplace_back(text.substr(start, end - start));
        start = end + 1;
    }
    return words;
}

std::string join(const std::vector<std::string>& words) {
    std::string text;
    for (const auto& item : words) {
        text += (text.empty() ? "" : " ") + item;
    }
    return text;
}

/** Combinations of number forms kept while building the variants of a phrase */
constexpr std::size_t MAX_COMBINATIONS = 256;

/** One place of the phrase: a word, or a run of digits with the ways to say it (the first is the original) */
struct Slot {
    std::vector<std::string> options;
};

}  // namespace

namespace {

/** The next code point of a UTF-8 text (an invalid byte is returned as itself) and how many bytes it takes */
char32_t nextCodePoint(std::string_view text, std::size_t at, std::size_t* length) {
    const auto byte = static_cast<unsigned char>(text[at]);
    std::size_t extra = 0;
    char32_t value = byte;
    if (byte >= 0xF0) {
        extra = 3;
        value = byte & 0x07U;
    } else if (byte >= 0xE0) {
        extra = 2;
        value = byte & 0x0FU;
    } else if (byte >= 0xC0) {
        extra = 1;
        value = byte & 0x1FU;
    }
    if (extra != 0 && at + extra >= text.size()) {  // cut short: the byte alone
        *length = 1;
        return byte;
    }
    for (std::size_t i = 1; i <= extra; ++i) {
        value = (value << 6U) | (static_cast<unsigned char>(text[at + i]) & 0x3FU);
    }
    *length = extra + 1;
    return value;
}

void appendUtf8(std::string& target, char32_t value) {
    if (value < 0x80) {
        target += static_cast<char>(value);
    } else if (value < 0x800) {
        target += static_cast<char>(0xC0U | (value >> 6U));
        target += static_cast<char>(0x80U | (value & 0x3FU));
    } else if (value < 0x10000) {
        target += static_cast<char>(0xE0U | (value >> 12U));
        target += static_cast<char>(0x80U | ((value >> 6U) & 0x3FU));
        target += static_cast<char>(0x80U | (value & 0x3FU));
    } else {
        target += static_cast<char>(0xF0U | (value >> 18U));
        target += static_cast<char>(0x80U | ((value >> 12U) & 0x3FU));
        target += static_cast<char>(0x80U | ((value >> 6U) & 0x3FU));
        target += static_cast<char>(0x80U | (value & 0x3FU));
    }
}

}  // namespace

std::string normalizeSpeech(std::string_view text) {
    std::string result;
    bool pendingSpace = false;
    for (std::size_t at = 0; at < text.size();) {
        std::size_t length = 1;
        char32_t value = nextCodePoint(text, at, &length);
        at += length;
        bool letter = false;
        if (value < 0x80) {
            letter = std::isalnum(static_cast<int>(value)) != 0 || value == U'\'';
            if (letter && value >= U'A' && value <= U'Z') {
                value += 0x20;
            }
        } else if (value >= 0xC0 && value <= 0xFF && value != 0xD7 && value != 0xF7) {
            // the letters of Latin-1 (accents, n with tilde, u with diaeresis): the Spanish model writes them
            letter = true;
            if (value <= 0xDE) {
                value += 0x20;
            }
        }
        if (letter) {
            if (pendingSpace && !result.empty()) {
                result += ' ';
            }
            pendingSpace = false;
            appendUtf8(result, value);
        } else {
            pendingSpace = true;  // also the punctuation of Spanish (inverted marks), quotation marks, dashes
        }
    }
    return result;
}

std::vector<std::string> spokenVariants(std::string_view text, std::size_t maxVariants) {
    return spokenVariants(text, "en", maxVariants);
}

std::vector<std::string> spokenVariants(std::string_view text, std::string_view language, std::size_t maxVariants) {
    const Lexicon& lexicon = lexiconOf(language);
    const std::string original = normalizeSpeech(text);
    if (original.empty() || maxVariants == 0) {
        return {};
    }
    auto words = split(original);
    for (auto& item : words) {
        if (lexicon.english && item == "niner") {
            item = "nine";  // the voices say "niner", the captain may not
        }
    }

    std::vector<Slot> slots;
    for (std::size_t i = 0; i < words.size();) {
        if (digitOf(lexicon, words[i]) < 0) {
            slots.push_back({{words[i]}});
            ++i;
            continue;
        }
        std::size_t end = i;
        std::vector<int> digits;
        while (end < words.size() && digitOf(lexicon, words[end]) >= 0) {
            digits.push_back(digitOf(lexicon, words[end]));
            ++end;
        }
        const bool beforeThousand = end < words.size() && words[end] == lexicon.thousand;
        const std::string_view decimal = lexicon.english ? "decimal" : "coma";
        const bool nextToDecimal = (i > 0 && words[i - 1] == decimal) || (end < words.size() && words[end] == decimal);
        Slot slot;
        slot.options.push_back(join({words.begin() + static_cast<std::ptrdiff_t>(i),
                                     words.begin() + static_cast<std::ptrdiff_t>(end)}));
        if (!nextToDecimal) {
            for (auto& form : formsOfRun(lexicon, digits, beforeThousand)) {
                slot.options.push_back(std::move(form));
            }
        }
        slots.push_back(std::move(slot));
        i = end;
    }

    // every combination of the forms of the numbers, the ones that change the least first
    struct Candidate {
        std::string text;
        int changes = 0;
    };
    std::vector<Candidate> candidates{{"", 0}};
    for (const auto& slot : slots) {
        std::vector<Candidate> next;
        for (const auto& candidate : candidates) {
            for (std::size_t i = 0; i < slot.options.size(); ++i) {
                next.push_back({candidate.text + (candidate.text.empty() ? "" : " ") + slot.options[i],
                                candidate.changes + (i == 0 ? 0 : 1)});
            }
        }
        if (next.size() > MAX_COMBINATIONS) {
            next.resize(MAX_COMBINATIONS);  // a phrase with many numbers: the first combinations are enough
        }
        candidates = std::move(next);
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) { return a.changes < b.changes; });

    std::vector<std::string> variants{original};
    for (auto& candidate : candidates) {
        if (variants.size() >= maxVariants) {
            break;
        }
        if (std::find(variants.begin(), variants.end(), candidate.text) == variants.end()) {
            variants.push_back(std::move(candidate.text));
        }
    }
    return variants;
}

}  // namespace vc::app
