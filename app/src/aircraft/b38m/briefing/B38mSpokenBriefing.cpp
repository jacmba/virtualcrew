#include "B38mSpokenBriefing.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <set>

#include "aircraft/b38m/B38mVariables.h"
#include "application/voice/SpokenNumbers.h"

namespace vc::b38m {

using app::SpokenNumber;
using domain::BriefingKind;
using domain::BriefingValues;
using Words = std::vector<std::string>;
using Phrase = std::vector<std::string>;

namespace {

/** What a field parser returns: the value and how many words it took */
struct Found {
    std::string value;
    std::size_t words = 0;
};
using FieldParser = std::function<std::optional<Found>(const Words&, std::size_t)>;
using Fillers = std::set<std::string>;

bool matchesAt(const Words& words, std::size_t at, const Phrase& phrase) {
    if (at + phrase.size() > words.size()) {
        return false;
    }
    return std::equal(phrase.begin(), phrase.end(), words.begin() + static_cast<std::ptrdiff_t>(at));
}

/**
 * Looks for a keyword (one of the `triggers`), skips up to `maxSkip` filler words ("is", "at") and reads the value
 * there. A keyword that is not followed by a valid value is skipped: recognition noise or talk about something else
 * ("before V1 we reject"). Every valid mention sets the field, so the last one wins.
 */
void scan(const Words& words, const std::vector<Phrase>& triggers, const Fillers& fillers, std::size_t maxSkip,
          const FieldParser& parse, const std::string& key, BriefingValues& values) {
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

std::optional<Found> numberInRange(const Words& words, std::size_t position, std::size_t maxDigits, long low,
                                   long high) {
    const auto number = app::parseSpokenNumber(words, position, maxDigits);
    if (!number || number->value < low || number->value > high) {
        return std::nullopt;
    }
    return Found{std::to_string(number->value), number->words};
}

FieldParser speed() {
    return [](const Words& words, std::size_t position) { return numberInRange(words, position, 3, 60, 400); };
}

FieldParser altitude(bool cruise = false) {
    return [cruise](const Words& words, std::size_t position) -> std::optional<Found> {
        const auto altitude = app::parseSpokenAltitude(words, position);
        if (!altitude) {
            return std::nullopt;
        }
        std::string text = altitude->text;
        if (cruise && !altitude->flightLevel) {
            // "cruise level three five zero" is a flight level, "thirty five thousand" too: the form writes FL350
            long level = -1;
            if (altitude->feet >= 100 && altitude->feet < 1000) {
                level = altitude->feet;
            } else if (altitude->feet >= 18000 && altitude->feet % 100 == 0) {
                level = altitude->feet / 100;
            }
            if (level >= 0) {
                char buffer[8];
                std::snprintf(buffer, sizeof buffer, "FL%03ld", level);
                text = buffer;
            }
        }
        return Found{text, altitude->words};
    };
}

/** A number that must be one of the choices of the field ("flaps one five" is 15, "flaps five one" is 5) */
FieldParser choiceNumber(std::vector<std::string> choices) {
    return [choices = std::move(choices)](const Words& words, std::size_t position) -> std::optional<Found> {
        for (const std::size_t digits : {std::size_t{2}, std::size_t{1}}) {
            const auto number = app::parseSpokenNumber(words, position, digits);
            if (number && std::find(choices.begin(), choices.end(), std::to_string(number->value)) != choices.end()) {
                return Found{std::to_string(number->value), number->words};
            }
        }
        return std::nullopt;
    };
}

/** One word that maps to a value of the field */
FieldParser wordChoice(std::initializer_list<std::pair<const char*, const char*>> table) {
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

/** "27L", "09": a runway number of 1 to 36 with an optional side */
std::optional<Found> runway(const Words& words, std::size_t position) {
    const auto number = app::parseSpokenNumber(words, position, 2);
    if (!number || number->value < 1 || number->value > 36) {
        return std::nullopt;
    }
    char text[4];
    std::snprintf(text, sizeof text, "%02ld", number->value);
    Found found{text, number->words};
    if (position + found.words < words.size()) {
        const std::string& side = words[position + found.words];
        const char letter = side == "left" || side == "l" ? 'L' : side == "right" || side == "r" ? 'R'
                            : side == "center" || side == "centre" || side == "c" ? 'C' : 0;
        if (letter != 0) {
            found.value += letter;
            ++found.words;
        }
    }
    return found;
}

/** Landing elevation in feet, below sea level with "minus" */
std::optional<Found> elevation(const Words& words, std::size_t position) {
    const bool negative = words[position] == "minus" || words[position] == "negative";
    const auto number = app::parseSpokenNumber(words, position + (negative ? 1 : 0), 5);
    if (!number || number->value > 15000 || (negative && number->value > 2000)) {
        return std::nullopt;
    }
    return Found{(negative && number->value != 0 ? "-" : "") + std::to_string(number->value),
                 number->words + (negative ? 1 : 0)};
}

std::vector<Phrase> speedTriggers(const char* name, std::initializer_list<const char*> extra = {}) {
    std::vector<Phrase> triggers;
    for (const char* v : {"v", "vee"}) {
        triggers.push_back({v, name});
    }
    for (const char* word : extra) {
        triggers.push_back({word});
    }
    return triggers;
}

/**
 * The ways the small model hears "v" in free dictation ("be one one four five", "we two one five two"). They are
 * ordinary words, so they only count when the speed follows digit by digit (three digits): "we two hundred" is not V2
 */
std::vector<Phrase> misheardSpeedTriggers(const char* name) {
    std::vector<Phrase> triggers;
    for (const char* v : {"be", "bee", "we", "vi"}) {
        triggers.push_back({v, name});
    }
    return triggers;
}

FieldParser speedDigitByDigit() {
    return [](const Words& words, std::size_t position) -> std::optional<Found> {
        const auto found = numberInRange(words, position, 3, 60, 400);
        if (!found || found->words != 3 || words[position + 1] == "hundred") {
            return std::nullopt;
        }
        return found;
    };
}

const Fillers COMMON_FILLERS = {"is", "are", "at", "of", "will", "be", "the", "to", "set", "for"};

Fillers with(std::initializer_list<const char*> extra) {
    Fillers fillers = COMMON_FILLERS;
    fillers.insert(extra.begin(), extra.end());
    return fillers;
}

bool contains(const Words& words, std::size_t from, std::size_t count, const char* word) {
    for (std::size_t i = from; i < words.size() && i < from + count; ++i) {
        if (words[i] == word) {
            return true;
        }
    }
    return false;
}

/** "2 then 1" and "1 then 2": the engine starts after the keyword ("start sequence engine two then one") */
void scanStartSequence(const Words& words, BriefingValues& values) {
    const auto parse = [](const Words& w, std::size_t position) -> std::optional<Found> {
        if (position + 2 >= w.size()) {
            return std::nullopt;
        }
        const auto engine = [](const std::string& word) { return word == "one" ? 1 : word == "two" ? 2 : 0; };
        const int first = engine(w[position]);
        std::size_t next = position + 1;
        if (w[next] == "followed" && next + 1 < w.size() && w[next + 1] == "by") {
            ++next;
        }
        if (w[next] != "then" && w[next] != "and" && w[next] != "followed" && w[next] != "by") {
            return std::nullopt;
        }
        ++next;
        if (next >= w.size() || first == 0) {
            return std::nullopt;
        }
        const int second = engine(w[next]);
        if (second == 0 || second == first) {
            return std::nullopt;
        }
        return Found{std::to_string(first) + " then " + std::to_string(second), next + 1 - position};
    };
    scan(words, {{"start", "sequence"}, {"engine", "start"}, {"engine", "starts"}, {"start"}, {"starting"}},
         {"engine", "engines", "number", "is", "will", "be", "the", "sequence", "order", "we", "start", "with"}, 4,
         parse, briefed::StartSequence, values);
}

void scanAntiIce(const Words& words, BriefingValues& values) {
    const std::vector<Phrase> triggers = {{"anti", "ice"}, {"antiice"}, {"anti", "icing"}};
    for (std::size_t at = 0; at < words.size(); ++at) {
        for (const auto& trigger : triggers) {
            if (!matchesAt(words, at, trigger)) {
                continue;
            }
            const std::size_t from = at + trigger.size();
            const bool negated = at > 0 && (words[at - 1] == "no" || words[at - 1] == "without");
            std::string result = negated ? "OFF" : "";
            // the first of: off, engine(s), wing(s), both, within a few words
            for (std::size_t i = from; i < words.size() && i < from + 7 && !negated; ++i) {
                const std::string& word = words[i];
                if (word == "off") {
                    result = "OFF";
                } else if (word == "engine" || word == "engines" || word == "eng") {
                    result = contains(words, i + 1, 3, "wing") || contains(words, i + 1, 3, "wings") ? "ENG+WING" : "ENG";
                } else if (word == "wing" || word == "wings" || word == "both") {
                    result = "ENG+WING";
                }
                if (!result.empty()) {
                    break;
                }
            }
            if (!result.empty()) {
                values[briefed::AntiIce] = result;
            }
            break;
        }
    }
}

void lastFlight(const Words& words, BriefingValues& values) {
    for (std::size_t at = 0; at + 1 < words.size(); ++at) {
        if (words[at] != "last" || words[at + 1] != "flight") {
            continue;
        }
        std::string result;
        for (std::size_t i = at + 2; i < words.size() && i < at + 7 && result.empty(); ++i) {
            if (words[i] == "no" || words[i] == "negative" || words[i] == "not") {
                result = "NO";
            } else if (words[i] == "yes" || words[i] == "affirm" || words[i] == "affirmative") {
                result = "YES";
            }
        }
        if (result.empty()) {
            const bool negated = (at >= 1 && (words[at - 1] == "not" || words[at - 1] == "no")) ||
                                 (at >= 2 && (words[at - 2] == "not" || words[at - 2] == "isn't"));
            result = negated ? "NO" : "YES";
        }
        values["lastFlight"] = result;
    }
}

/** The type of the approach: "ils", "rnav approach", "visual approach" ... (the weak words only next to "approach") */
void approachType(const Words& words, BriefingValues& values) {
    struct Kind {
        const char* word;
        const char* value;
        bool needsApproach;
    };
    static const Kind kinds[] = {{"ils", "ILS", false},      {"rnav", "RNAV", false}, {"rnp", "RNAV", false},
                                 {"vor", "VOR", true},       {"localizer", "LOC", true}, {"loc", "LOC", true},
                                 {"ndb", "NDB", true},       {"visual", "VISUAL", true}};
    for (std::size_t i = 0; i < words.size(); ++i) {
        for (const auto& kind : kinds) {
            if (words[i] != kind.word) {
                continue;
            }
            const std::size_t from = i >= 2 ? i - 2 : 0;
            const bool near = contains(words, from, 5, "approach");
            if (!kind.needsApproach || near) {
                values["approach"] = kind.value;
            }
        }
    }
}

}  // namespace

BriefingValues parseSpokenBriefing(BriefingKind kind, std::string_view transcript) {
    const Words words = app::spokenWords(transcript);
    BriefingValues values;

    scan(words, {{"runway"}, {"rwy"}, {"runaway"}, {"run", "way"}}, with({"in", "use", "takeoff", "departure", "landing", "number"}), 3, runway,
         "runway", values);
    const auto speedFillers = with({"speed", "equals", "knots", "plus"});
    if (kind == BriefingKind::Takeoff) {
        scan(words, {{"flaps"}, {"flap"}}, with({"setting", "takeoff"}), 2, choiceNumber({"1", "5", "10", "15", "25"}),
             briefed::TakeoffFlaps, values);
        scan(words, misheardSpeedTriggers("one"), {}, 0, speedDigitByDigit(), "v1", values);
        scan(words, speedTriggers("one", {"v1"}), speedFillers, 2, speed(), "v1", values);
        auto rotation = speedTriggers("r", {"vr", "rotate", "rotation"});
        for (auto& trigger : speedTriggers("are")) {
            rotation.push_back(std::move(trigger));
        }
        scan(words, {{"br"}}, {}, 0, speedDigitByDigit(), "vr", values);
        scan(words, rotation, speedFillers, 2, speed(), "vr", values);
        scan(words, misheardSpeedTriggers("two"), {}, 0, speedDigitByDigit(), "v2", values);
        scan(words, speedTriggers("two", {"v2"}), speedFillers, 2, speed(), "v2", values);
        scan(words, {{"initial"}, {"cleared", "to"}, {"climb", "to"}, {"climbing", "to"}, {"climb", "and", "maintain"}},
             with({"altitude", "climb", "maintain", "and"}), 3, altitude(), briefed::InitialAltitude, values);
        scan(words, {{"cruise"}, {"cruising"}}, with({"altitude", "level", "and", "flight"}), 3, altitude(true),
             briefed::CruiseAltitude, values);
        scan(words, {{"qnh"}, {"q", "n", "h"}, {"altimeter"}, {"pressure"}}, with({"set", "setting"}), 2,
             [](const Words& w, std::size_t p) { return numberInRange(w, p, 4, 900, 1100); }, briefed::Qnh, values);
        scan(words, {{"packs"}, {"pack"}}, with({"takeoff", "normal"}), 3,
             wordChoice({{"off", "OFF"}, {"on", "ON"}, {"auto", "ON"}}), briefed::TakeoffPacks, values);
        scan(words, {{"landing", "elevation"}, {"field", "elevation"}, {"destination", "elevation"}}, COMMON_FILLERS, 2,
             elevation, briefed::LandingElevation, values);
        scanStartSequence(words, values);
        scanAntiIce(words, values);
    } else {
        approachType(words, values);
        scan(words, {{"minimums"}, {"minimum"}, {"minima"}, {"decision", "altitude"}, {"decision", "height"}, {"da"},
                     {"dh"}, {"mda"}},
             with({"altitude", "height", "barometric", "radio"}), 3,
             [](const Words& w, std::size_t p) -> std::optional<Found> {
                 auto found = numberInRange(w, p, 4, 50, 3000);
                 if (found && p + found->words < w.size() &&
                     (w[p + found->words] == "feet" || w[p + found->words] == "ft")) {
                     ++found->words;
                 }
                 return found;
             },
             "minimums", values);
        scan(words, {{"flaps"}, {"flap"}}, with({"setting", "landing"}), 2, choiceNumber({"30", "40"}),
             briefed::LandingFlaps, values);
        scan(words, {{"autobrake"}, {"auto", "brake"}, {"autobrakes"}}, with({"setting", "level", "position"}), 3,
             wordChoice({{"one", "1"}, {"two", "2"}, {"three", "3"}, {"max", "MAX"}, {"maximum", "MAX"}}),
             briefed::Autobrake, values);
        scan(words, {{"vref"}, {"v", "ref"}, {"vee", "ref"}, {"reference", "speed"}, {"approach", "speed"}},
             speedFillers, 2, speed(), "vref", values);
        scan(words, {{"go", "around", "altitude"}, {"missed", "approach", "altitude"}, {"go", "around"},
                     {"missed", "approach"}, {"missed"}},
             with({"altitude", "climb", "climbing", "maintain", "and", "straight", "ahead", "we", "standard",
                   "level", "initially"}),
             5, altitude(), "goAroundAltitude", values);
        lastFlight(words, values);
    }
    return values;
}

}  // namespace vc::b38m
