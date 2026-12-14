#include "A32xSpokenBriefing.h"

#include <cstdio>

#include "A32xBriefingScan.h"
#include "application/voice/SpokenNumbers.h"

namespace vc::a32x {

using domain::BriefingKind;
using domain::BriefingValues;
using namespace briefscan;

namespace {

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

FieldParser altitude(bool feetOnly = false) {
    return [feetOnly](const Words& words, std::size_t position) -> std::optional<Found> {
        const auto altitude = app::parseSpokenAltitude(words, position);
        if (!altitude || (feetOnly && altitude->flightLevel)) {
            return std::nullopt;
        }
        return Found{altitude->text, altitude->words};
    };
}


/** The transition level as the flight level number ("70" is FL070): "flight level seven zero" or just "seven zero" */
FieldParser transitionLevel() {
    return [](const Words& words, std::size_t position) -> std::optional<Found> {
        if (const auto level = altitude()(words, position); level && level->value.starts_with("FL")) {
            return Found{std::to_string(std::stol(level->value.substr(2))), level->words};
        }
        return numberInRange(words, position, 3, 10, 600);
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

/** The ways the small model hears "v" before a speed said digit by digit ("be one one four five") */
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

Fillers with(std::initializer_list<const char*> extra) { return merged(COMMON_FILLERS, extra); }

/** FLEX: "flex five eight", "flex temperature fifty eight degrees"; TOGA when no temperature is given */
void scanFlex(const Words& words, BriefingValues& values) {
    scan(words, {{"flex"}, {"flexible"}, {"flecs"}}, with({"temperature", "temp", "degrees", "of", "takeoff"}), 3,
         [](const Words& w, std::size_t p) -> std::optional<Found> {
             auto found = numberInRange(w, p, 2, 30, 80);
             if (found && p + found->words < w.size() && (w[p + found->words] == "degrees")) {
                 ++found->words;
             }
             return found;
         },
         "flex", values);
    if (values.count("flex") == 0) {
        for (std::size_t i = 0; i < words.size(); ++i) {
            if (words[i] == "toga" && !(i > 0 && (words[i - 1] == "no" || words[i - 1] == "not"))) {
                values["flex"] = "TOGA";
            }
        }
    }
}

/** The anti-ice after start: "anti ice off", "anti ice engines", "anti ice engines and wings" (as the 737 parser does) */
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
                values["antiIce"] = result;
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
            if (!kind.needsApproach || contains(words, from, 5, "approach")) {
                values["approach"] = kind.value;
            }
        }
    }
}

const std::vector<std::string> ONES = {"one", "1", "won"};
const std::vector<std::string> TWOS = {"two", "2"};
const std::vector<std::string> THREES = {"three", "3"};
const std::vector<std::string> PLUS = {"plus", "and", "with"};
const std::vector<std::string> EFFE = {"f", "ef", "eff", "flap", "flaps"};
const std::vector<std::string> FULL = {"full"};

std::vector<Phrase> confTriggers() {
    return {{"conf"}, {"config"}, {"configuration"}, {"flaps"}, {"flap"}, {"confs"}};
}

}  // namespace

BriefingValues parseSpokenBriefing(BriefingKind kind, std::string_view transcript) {
    const Words words = app::spokenWords(transcript);
    BriefingValues values;

    scan(words, {{"runway"}, {"rwy"}, {"runaway"}, {"run", "way"}},
         with({"in", "use", "takeoff", "departure", "landing", "number"}), 3, runway, "runway", values);
    const auto speedFillers = with({"speed", "equals", "knots", "plus"});
    if (kind == BriefingKind::Takeoff) {
        scan(words, confTriggers(), with({"setting", "takeoff"}), 2,
             confParser(false, ONES, TWOS, THREES, PLUS, EFFE, FULL), "conf", values);
        scanFlex(words, values);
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
             with({"altitude", "climb", "maintain", "and"}), 3, altitude(), "initialAltitude", values);
        scan(words, {{"transition", "altitude"}, {"transition"}}, with({"altitude"}), 2, altitude(true),
             "transitionAltitude", values);
        scan(words, {{"packs"}, {"pack"}}, with({"takeoff", "normal"}), 3,
             wordChoice({{"off", "OFF"}, {"on", "ON"}, {"auto", "ON"}}), "packs", values);
        scanAntiIce(words, values);
    } else {
        approachType(words, values);
        scan(words, {{"transition", "level"}, {"transition", "flight", "level"}}, with({"level", "flight"}), 2,
             transitionLevel(), "transitionLevel", values);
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
        scan(words, confTriggers(), with({"setting", "landing"}), 2,
             confParser(true, ONES, TWOS, THREES, PLUS, EFFE, FULL), "conf", values);
        scan(words, {{"autobrake"}, {"auto", "brake"}, {"autobrakes"}}, with({"setting", "level", "position"}), 3,
             wordChoice({{"low", "LO"}, {"lo", "LO"}, {"medium", "MED"}, {"med", "MED"}, {"mid", "MED"},
                         {"max", "MAX"}, {"maximum", "MAX"}}),
             "autobrake", values);
        scan(words, {{"vapp"}, {"v", "app"}, {"vee", "app"}, {"v", "ap"}, {"vee", "ap"}, {"approach", "speed"}},
             speedFillers, 2, speed(), "vapp", values);
        scan(words, {{"go", "around", "altitude"}, {"missed", "approach", "altitude"}, {"go", "around"},
                     {"missed", "approach"}, {"missed"}},
             with({"altitude", "climb", "climbing", "maintain", "and", "straight", "ahead", "we", "standard",
                   "level", "initially"}),
             5, altitude(), "goAroundAltitude", values);
        lastFlight(words, values);
    }
    return values;
}

}  // namespace vc::a32x
