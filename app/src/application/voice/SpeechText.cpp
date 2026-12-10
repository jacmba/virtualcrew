#include "application/voice/SpeechText.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace vc::app {

namespace {

constexpr std::array<std::string_view, 10> DIGIT_WORDS = {"zero", "one", "two",   "three", "four",
                                                          "five", "six", "seven", "eight", "nine"};
constexpr std::array<std::string_view, 10> TEEN_WORDS = {"ten",     "eleven",  "twelve",    "thirteen", "fourteen",
                                                         "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
constexpr std::array<std::string_view, 10> TENS_WORDS = {"",      "",      "twenty", "thirty", "forty",
                                                         "fifty", "sixty", "seventy", "eighty", "ninety"};

/** The digit a word stands for ("niner" is the spelling of the voices), -1 if it is not a digit */
int digitOf(std::string_view word) {
    if (word == "niner") {
        return 9;
    }
    for (std::size_t i = 0; i < DIGIT_WORDS.size(); ++i) {
        if (word == DIGIT_WORDS[i]) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

/** 10..99 as said: "thirty", "twenty seven" */
std::string cardinal(int value) {
    if (value < 20) {
        return std::string(TEEN_WORDS[static_cast<std::size_t>(value - 10)]);
    }
    std::string text(TENS_WORDS[static_cast<std::size_t>(value / 10)]);
    if (value % 10 != 0) {
        text += ' ';
        text += DIGIT_WORDS[static_cast<std::size_t>(value % 10)];
    }
    return text;
}

std::string word(int digit) {
    return std::string(DIGIT_WORDS[static_cast<std::size_t>(digit)]);
}

/** The other ways to say a run of digits (the digits one by one are the original, not repeated here) */
std::vector<std::string> formsOfRun(const std::vector<int>& d, bool beforeThousand) {
    std::vector<std::string> forms;
    if (d.front() == 0) {
        return forms;  // "zero five": a code or a runway, not a quantity
    }
    switch (d.size()) {
        case 2:
            forms.push_back(cardinal(d[0] * 10 + d[1]));
            break;
        case 3:
            if (beforeThousand) {
                break;
            } else if (const int rest = d[1] * 10 + d[2]; rest == 0) {
                forms.push_back(word(d[0]) + " hundred");
            } else if (d[1] == 0) {
                forms.push_back(word(d[0]) + " oh " + word(d[2]));
                forms.push_back(word(d[0]) + " hundred " + word(d[2]));
                forms.push_back(word(d[0]) + " hundred and " + word(d[2]));
            } else {
                forms.push_back(word(d[0]) + " " + cardinal(rest));
                forms.push_back(word(d[0]) + " hundred " + cardinal(rest));
                forms.push_back(word(d[0]) + " hundred and " + cardinal(rest));
            }
            break;
        case 4:
            if (beforeThousand) {
                break;
            } else if (const int low = d[2] * 10 + d[3]; low == 0 && d[1] == 0) {
                forms.push_back(word(d[0]) + " thousand");
            } else if (low == 0) {
                forms.push_back(cardinal(d[0] * 10 + d[1]) + " hundred");
            } else if (low < 10) {
                forms.push_back(cardinal(d[0] * 10 + d[1]) + " oh " + word(d[3]));
            } else {
                forms.push_back(cardinal(d[0] * 10 + d[1]) + " " + cardinal(low));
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

std::string normalizeSpeech(std::string_view text) {
    std::string result;
    bool pendingSpace = false;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) != 0 || c == '\'') {
            if (pendingSpace && !result.empty()) {
                result += ' ';
            }
            pendingSpace = false;
            result += static_cast<char>(std::tolower(byte));
        } else {
            pendingSpace = true;
        }
    }
    return result;
}

std::vector<std::string> spokenVariants(std::string_view text, std::size_t maxVariants) {
    const std::string original = normalizeSpeech(text);
    if (original.empty() || maxVariants == 0) {
        return {};
    }
    auto words = split(original);
    for (auto& item : words) {
        if (item == "niner") {
            item = "nine";  // the voices say "niner", the captain may not
        }
    }

    std::vector<Slot> slots;
    for (std::size_t i = 0; i < words.size();) {
        if (digitOf(words[i]) < 0) {
            slots.push_back({{words[i]}});
            ++i;
            continue;
        }
        std::size_t end = i;
        std::vector<int> digits;
        while (end < words.size() && digitOf(words[end]) >= 0) {
            digits.push_back(digitOf(words[end]));
            ++end;
        }
        const bool beforeThousand = end < words.size() && words[end] == "thousand";
        const bool nextToDecimal = (i > 0 && words[i - 1] == "decimal") || (end < words.size() && words[end] == "decimal");
        Slot slot;
        slot.options.push_back(join({words.begin() + static_cast<std::ptrdiff_t>(i),
                                     words.begin() + static_cast<std::ptrdiff_t>(end)}));
        if (!nextToDecimal) {
            for (auto& form : formsOfRun(digits, beforeThousand)) {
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
