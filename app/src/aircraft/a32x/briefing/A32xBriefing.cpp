#include "A32xBriefing.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "aircraft/a32x/A32xVariables.h"
#include "domain/Phrases.h"

namespace vc::a32x {

using domain::BriefingKind;
using domain::CrewRole;
using domain::PhraseId;
using domain::Utterance;
using domain::Utterances;
namespace phrases = domain::phrases;

namespace {

std::string speedDefault(const domain::VariableReader& aircraft, std::string_view name) {
    const double value = aircraft.read(name);
    return !std::isnan(value) && value > 0.0 ? std::to_string(std::lround(value)) : "";
}

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

class Briefing {
public:
    explicit Briefing(const domain::BriefingValues& values) : values_(values) {}

    [[nodiscard]] std::string value(const std::string& key) const {
        const auto it = values_.find(key);
        return it == values_.end() ? "" : it->second;
    }

    /** The PF says the item followed by the value as words; nothing if the value is not understood */
    void item(const PhraseId& label, const std::vector<PhraseId>& words) {
        if (words.empty()) {
            return;
        }
        std::vector<PhraseId> parts{label};
        parts.insert(parts.end(), words.begin(), words.end());
        add(parts);
    }

    /** A free text item, confirmed with a generic phrase */
    void freeText(const PhraseId& label, const std::string& key) {
        if (!value(key).empty()) {
            add({label, "brAsDiscussed"});
        }
    }

    void add(const std::vector<PhraseId>& parts) {
        auto utterances = phrases::say(CrewRole::PilotFlying, parts);
        speech_.insert(speech_.end(), utterances.begin(), utterances.end());
    }

    void say(Utterance utterance) { speech_.push_back(std::move(utterance)); }

    Utterances take() { return std::move(speech_); }

private:
    const domain::BriefingValues& values_;
    Utterances speech_;
};

std::vector<PhraseId> speedWords(const std::string& text) {
    try {
        return phrases::digits(std::to_string(std::lround(std::stod(text))));
    } catch (const std::exception&) {
        return {};
    }
}

std::vector<PhraseId> numberWords(const std::string& text) {
    try {
        return phrases::number(std::stod(text));
    } catch (const std::exception&) {
        return {};
    }
}

/** The CONF as the lever position: "1+F" or "1" is 1, "2", "3", "FULL" or "4" is 4; 0 if not understood */
int confPosition(const std::string& text) {
    const std::string value = upper(text);
    if (value == "1+F" || value == "1" || value == "1F" || value == "ONE") return 1;
    if (value == "2") return 2;
    if (value == "3") return 3;
    if (value == "FULL" || value == "4") return 4;
    return 0;
}

std::vector<PhraseId> confWords(const std::string& text) {
    switch (confPosition(text)) {
        case 1: return {"confOnePlusF"};
        case 2: return {"confTwo"};
        case 3: return {"confThree"};
        case 4: return {"confFull"};
        default: return {};
    }
}

/** Autobrake LO, MED, MAX (or 1, 2, 3) as a level 1 to 3, 0 if not understood */
int autobrakeLevel(const std::string& text) {
    const std::string value = upper(text);
    if (value == "LO" || value == "LOW" || value == "1") return 1;
    if (value == "MED" || value == "MEDIUM" || value == "2") return 2;
    if (value == "MAX" || value == "3") return 3;
    return 0;
}

std::vector<PhraseId> autobrakeWords(const std::string& text) {
    switch (autobrakeLevel(text)) {
        case 1: return {"respLow"};
        case 2: return {"respMedium"};
        case 3: return {"respMax"};
        default: return {};
    }
}

std::vector<PhraseId> approachWords(const std::string& text) {
    const std::string value = upper(text);
    if (value.starts_with("ILS")) return {"apIls"};
    if (value.starts_with("RNAV") || value.starts_with("RNP")) return {"apRnav"};
    if (value.starts_with("VOR")) return {"apVor"};
    if (value.starts_with("LOC")) return {"apLoc"};
    if (value.starts_with("NDB")) return {"apNdb"};
    if (value.starts_with("VIS")) return {"apVisual"};
    return {};
}

/**
 * The transition level as the flight level number: "70", "FL070", "070" are 70; "7000" (feet) is 70 as well; 0 if it is not a
 * level (10 to 600)
 */
int transitionLevelNumber(const std::string& text) {
    std::string digits;
    for (const char c : text) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            digits.push_back(c);
        }
    }
    if (digits.empty() || digits.size() > 5) {
        return 0;
    }
    int value = std::stoi(digits);
    if (value >= 1000 && value % 100 == 0) {
        value /= 100;
    }
    return value >= 10 && value <= 600 ? value : 0;
}

std::vector<PhraseId> withFeet(std::vector<PhraseId> words) {
    if (!words.empty()) {
        words.emplace_back("numFeet");
    }
    return words;
}

}  // namespace

std::vector<app::BriefingField> briefingFields(BriefingKind kind, const domain::VariableReader& aircraft) {
    using Type = app::BriefingField::Type;
    if (kind == BriefingKind::Takeoff) {
        return {
            {"runway", "Runway", ""},
            {"sid", "SID", ""},
            {"initialAltitude", "Initial altitude (e.g. 5000, FL070)", ""},
            {"transitionAltitude", "Transition altitude (ft)", "", Type::Number},
            {"conf", "Takeoff CONF", "1+F", Type::Choice, {"1+F", "2", "3"}},
            {"flex", "FLEX temperature (e.g. 58) or TOGA", ""},
            {"v1", "V1", speedDefault(aircraft, var::PerfV1), Type::Number},
            {"vr", "VR", speedDefault(aircraft, var::PerfVr), Type::Number},
            {"v2", "V2", speedDefault(aircraft, var::PerfV2), Type::Number},
            {"packs", "Packs for takeoff", "ON", Type::Choice, {"ON", "OFF"}},
            {"antiIce", "Anti-ice after start", "OFF", Type::Choice, {"OFF", "ENG", "ENG+WING"}},
            {"engineFailure", "Engine failure procedure", ""},
            {"threats", "Threats", ""},
        };
    }
    return {
        {"runway", "Runway", ""},
        {"transitionLevel", "Transition level (FL, e.g. 70 for FL070)", "", Type::Number},
        {"approach", "Approach", "ILS", Type::Choice, {"ILS", "RNAV", "VOR", "LOC", "NDB", "VISUAL"}},
        {"minimums", "Minimums (ft)", "", Type::Number},
        {"conf", "Landing CONF", "FULL", Type::Choice, {"3", "FULL"}},
        {"autobrake", "Autobrake", "MED", Type::Choice, {"LO", "MED", "MAX"}},
        {"vapp", "VAPP", "", Type::Number},
        {"goAroundAltitude", "Go-around altitude", ""},
        {"lastFlight", "Last flight of the day", "NO", Type::Choice, {"NO", "YES"}},
        {"threats", "Threats", ""},
    };
}

domain::BriefingValues briefingVariables(BriefingKind kind, domain::BriefingValues values) {
    if (const auto conf = values.find(briefed::TakeoffConf); conf != values.end()) {
        // the takeoff CONF is 1, 2 or 3 (the landing CONF 3 or 4); anything else is not briefed
        const int position = confPosition(conf->second);
        const bool valid = kind == BriefingKind::Takeoff ? position >= 1 && position <= 3
                                                         : position == 3 || position == 4;
        conf->second = std::to_string(valid ? position : 0);
        if (kind == BriefingKind::Approach && !valid) {
            conf->second = std::to_string(flaps::Full);
        }
    }
    if (kind == BriefingKind::Takeoff) {
        // the packs for the takeoff: OFF is packsOff 1, ON 0
        if (const auto packs = values.find("packs"); packs != values.end()) {
            values[briefed::PacksOff] = upper(packs->second) == "OFF" ? "1" : "0";
        }
        // the anti-ice after start: OFF, ENG, ENG+WING (also "ENG + WING") → antiIce::
        if (const auto ice = values.find(briefed::AntiIce); ice != values.end()) {
            const std::string text = upper(ice->second);
            ice->second = std::to_string(text.find("WING") != std::string::npos ? antiIce::EngineAndWing
                                         : text.find("ENG") != std::string::npos ? antiIce::Engine
                                                                                 : antiIce::Off);
        }
    } else {
        if (const auto last = values.find(briefed::LastFlight); last != values.end()) {
            last->second = upper(last->second) == "YES" || last->second == "1" ? "1" : "0";
        } else {
            values[briefed::LastFlight] = "0";
        }
        if (const auto brake = values.find(briefed::Autobrake); brake != values.end()) {
            brake->second = std::to_string(autobrakeLevel(brake->second));
        }
        if (const auto level = values.find(briefed::TransitionLevel); level != values.end()) {
            level->second = std::to_string(transitionLevelNumber(level->second));
        }
    }
    return values;
}

Utterances briefingSpeech(BriefingKind kind, const domain::BriefingValues& values) {
    Briefing briefing(values);
    const bool takeoff = kind == BriefingKind::Takeoff;

    briefing.say(Utterance::pf(takeoff ? "brReadyDeparture" : "brReadyApproach"));
    briefing.say(Utterance::pm("goAhead"));

    if (takeoff) {
        briefing.item("brRunway", phrases::runway(briefing.value("runway")));
        briefing.item("brSid", phrases::spelled(briefing.value("sid")));
        briefing.item("brInitialAltitude", phrases::altitude(briefing.value("initialAltitude")));
        briefing.item("brTransitionAltitude", phrases::altitude(briefing.value("transitionAltitude")));
        briefing.item("brConf", confWords(briefing.value("conf")));
        const std::string flex = briefing.value("flex");
        if (upper(flex) == "TOGA") {
            briefing.add({"brTakeoffThrust", "brToga"});
        } else {
            briefing.item("brFlex", numberWords(flex));
        }
        briefing.item("brVOne", speedWords(briefing.value("v1")));
        briefing.item("brVR", speedWords(briefing.value("vr")));
        briefing.item("brVTwo", speedWords(briefing.value("v2")));
        if (!briefing.value("packs").empty()) {
            briefing.add({"brPacks", upper(briefing.value("packs")) == "OFF" ? "respOff" : "respOn"});
        }
        briefing.freeText("brEngineFailure", "engineFailure");
    } else {
        briefing.item("brApproach", approachWords(briefing.value("approach")));
        briefing.item("brRunway", phrases::runway(briefing.value("runway")));
        if (const int level = transitionLevelNumber(briefing.value("transitionLevel")); level > 0) {
            char text[8];
            std::snprintf(text, sizeof text, "FL%03d", level);
            briefing.item("brTransitionLevel", phrases::altitude(text));
        }
        briefing.item("brMinimums", withFeet(numberWords(briefing.value("minimums"))));
        briefing.item("brConf", confWords(briefing.value("conf")));
        briefing.item("brAutobrake", autobrakeWords(briefing.value("autobrake")));
        briefing.item("brVapp", speedWords(briefing.value("vapp")));
        briefing.item("brGoAroundAltitude", phrases::altitude(briefing.value("goAroundAltitude")));
    }
    briefing.freeText("brThreats", "threats");

    briefing.say(Utterance::pf("brAnyQuestions"));
    briefing.say(Utterance::pm("noQuestions"));
    return briefing.take();
}

}  // namespace vc::a32x
