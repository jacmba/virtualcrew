#pragma once

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domain/Sop.h"

/**
 * Internal helpers of the spoken briefing parsers (English and Spanish): a keyword scan over the words of the
 * transcript. Not part of the module interface.
 */
namespace vc::a32x::briefscan {

using Words = std::vector<std::string>;
using Phrase = std::vector<std::string>;
using Fillers = std::set<std::string>;

/** What a field parser returns: the value and how many words it took */
struct Found {
    std::string value;
    std::size_t words = 0;
};
using FieldParser = std::function<std::optional<Found>(const Words&, std::size_t)>;

inline bool matchesAt(const Words& words, std::size_t at, const Phrase& phrase) {
    if (at + phrase.size() > words.size()) {
        return false;
    }
    return std::equal(phrase.begin(), phrase.end(), words.begin() + static_cast<std::ptrdiff_t>(at));
}

/**
 * Looks for a keyword (one of the `triggers`), skips up to `maxSkip` filler words and reads the value there. A keyword
 * that is not followed by a valid value is skipped: recognition noise or talk about something else. Every valid mention
 * sets the field, so the last one wins.
 */
inline void scan(const Words& words, const std::vector<Phrase>& triggers, const Fillers& fillers, std::size_t maxSkip,
                 const FieldParser& parse, const std::string& key, domain::BriefingValues& values) {
    for (std::size_t at = 0; at < words.size(); ++at) {
        for (const auto& trigger : triggers) {
            if (!matchesAt(words, at, trigger)) {
                continue;
            }
            std::size_t position = at + trigger.size();
            bool found = false;
            for (std::size_t skipped = 0; position < words.size(); ++skipped, ++position) {
                if (const auto value = parse(words, position)) {
                    values[key] = value->value;
                    at = position + value->words - 1;  // the value is not the start of another keyword
                    found = true;
                    break;
                }
                if (skipped >= maxSkip || fillers.count(words[position]) == 0) {
                    break;
                }
            }
            if (found) {
                break;
            }
        }
    }
}

/** One word that maps to a value of the field */
inline FieldParser wordChoice(std::initializer_list<std::pair<const char*, const char*>> table) {
    std::vector<std::pair<std::string, std::string>> map(table.begin(), table.end());
    return [map](const Words& words, std::size_t position) -> std::optional<Found> {
        for (const auto& [word, value] : map) {
            if (words[position] == word) {
                return Found{value, 1};
            }
        }
        return std::nullopt;
    };
}

inline bool contains(const Words& words, std::size_t from, std::size_t count, const char* word) {
    for (std::size_t i = from; i < words.size() && i < from + count; ++i) {
        if (words[i] == word) {
            return true;
        }
    }
    return false;
}

inline bool containsAny(const Words& words, std::size_t from, std::size_t count,
                        std::initializer_list<const char*> names) {
    return std::any_of(names.begin(), names.end(), [&](const char* name) { return contains(words, from, count, name); });
}

inline bool isAny(const std::string& word, std::initializer_list<const char*> names) {
    return std::any_of(names.begin(), names.end(), [&](const char* name) { return word == name; });
}

inline Fillers merged(Fillers fillers, std::initializer_list<const char*> extra) {
    fillers.insert(extra.begin(), extra.end());
    return fillers;
}

/**
 * The CONF after its keyword: "one" ("one plus f", "one and f": CONF 1+F), "two", "three", "full". The takeoff accepts
 * 1, 2 and 3 (value "1+F", "2", "3"), the landing 3 and "FULL".
 * @param numbers the words of one, two, three; @param plus the words that join the F; @param effe the words of the F;
 * @param full the words of full
 */
inline FieldParser confParser(bool landing, std::vector<std::string> ones, std::vector<std::string> twos,
                              std::vector<std::string> threes, std::vector<std::string> plus,
                              std::vector<std::string> effe, std::vector<std::string> full) {
    return [=](const Words& words, std::size_t position) -> std::optional<Found> {
        const auto in = [](const std::vector<std::string>& set, const std::string& word) {
            return std::find(set.begin(), set.end(), word) != set.end();
        };
        const std::string& word = words[position];
        if (landing) {
            if (in(threes, word)) return Found{"3", 1};
            if (in(full, word)) return Found{"FULL", 1};
            return std::nullopt;
        }
        if (in(twos, word)) return Found{"2", 1};
        if (in(threes, word)) return Found{"3", 1};
        if (in(ones, word)) {
            std::size_t taken = 1;
            if (position + taken < words.size() && in(plus, words[position + taken])) {
                ++taken;
            }
            if (position + taken < words.size() && in(effe, words[position + taken])) {
                ++taken;
            }
            return Found{"1+F", taken};
        }
        return std::nullopt;
    };
}

}  // namespace vc::a32x::briefscan
