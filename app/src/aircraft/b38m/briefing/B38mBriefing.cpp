#include "B38mBriefing.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

#include "aircraft/b38m/B38mVariables.h"
#include "domain/Phrases.h"

namespace vc::b38m {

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
    Briefing(const domain::BriefingValues& values) : values_(values) {}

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

std::vector<PhraseId> numberWords(const std::string& text) {
    try {
        return phrases::number(std::stod(text));
    } catch (const std::exception&) {
        return {};
    }
}

std::vector<PhraseId> speedWords(const std::string& text) {
    try {
        return phrases::digits(std::to_string(std::lround(std::stod(text))));
    } catch (const std::exception&) {
        return {};
    }
}

std::vector<PhraseId> autobrakeWords(const std::string& text) {
    const std::string value = upper(text);
    if (value == "RTO") return {"respRto"};
    if (value == "MAX") return {"respMax"};
    if (value == "OFF") return {"respOff"};
    if (value.size() == 1 && value[0] >= '1' && value[0] <= '3') return {phrases::digit(value[0] - '0')};
    return {};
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
            {briefed::InitialAltitude, "Initial altitude (e.g. 5000, FL070)", ""},
            {briefed::Qnh, "QNH (hPa)", "", Type::Number},
            {briefed::TakeoffFlaps, "Flaps", "5", Type::Choice, {"1", "5", "10", "15", "25"}},
            {"v1", "V1", speedDefault(aircraft, var::V1), Type::Number},
            {"vr", "VR", speedDefault(aircraft, var::VR), Type::Number},
            {"v2", "V2", speedDefault(aircraft, var::V2), Type::Number},
            {"thrust", "Takeoff thrust (e.g. TO-1, assumed temperature)", ""},
            {briefed::AntiIce, "Anti-ice after start", "OFF", Type::Choice, {"OFF", "ENG", "ENG+WING"}},
            {briefed::TakeoffPacks, "Packs for takeoff", "OFF", Type::Choice, {"OFF", "ON"}},
            {briefed::StartSequence, "Start sequence", "2 then 1", Type::Choice, {"2 then 1", "1 then 2"}},
            {briefed::CruiseAltitude, "Cruise altitude for the pressurization (e.g. FL350)", ""},
            {briefed::LandingElevation, "Landing elevation for the pressurization (ft)", "", Type::Number, {}, true},
            {"engineFailure", "Engine failure procedure", ""},
            {"threats", "Threats", ""},
        };
    }
    return {
        {"runway", "Runway", ""},
        {"approach", "Approach", "ILS", Type::Choice, {"ILS", "RNAV", "VOR", "LOC", "NDB", "VISUAL"}},
        {"minimums", "Minimums (ft)", "", Type::Number},
        {briefed::LandingFlaps, "Landing flaps", "30", Type::Choice, {"30", "40"}},
        {briefed::Autobrake, "Autobrake", "2", Type::Choice, {"1", "2", "3", "MAX"}},
        {"vref", "VREF", "", Type::Number},
        {"goAroundAltitude", "Go-around altitude", ""},
        {briefed::LastFlight, "Last flight of the day", "NO", Type::Choice, {"NO", "YES"}},
        {"threats", "Threats", ""},
    };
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
        briefing.item("brFlaps", numberWords(briefing.value(briefed::TakeoffFlaps)));
        briefing.item("brVOne", speedWords(briefing.value("v1")));
        briefing.item("brVR", speedWords(briefing.value("vr")));
        briefing.item("brVTwo", speedWords(briefing.value("v2")));
        briefing.freeText("brTakeoffThrust", "thrust");
        briefing.add({"brAutobrake", "respRto"});
        briefing.freeText("brEngineFailure", "engineFailure");
    } else {
        briefing.item("brApproach", approachWords(briefing.value("approach")));
        briefing.item("brRunway", phrases::runway(briefing.value("runway")));
        briefing.item("brMinimums", withFeet(numberWords(briefing.value("minimums"))));
        briefing.item("brLandingFlaps", numberWords(briefing.value(briefed::LandingFlaps)));
        briefing.item("brAutobrake", autobrakeWords(briefing.value(briefed::Autobrake)));
        briefing.item("brVref", speedWords(briefing.value("vref")));
        briefing.item("brGoAroundAltitude", phrases::altitude(briefing.value("goAroundAltitude")));
    }
    briefing.freeText("brThreats", "threats");

    briefing.say(Utterance::pf("brAnyQuestions"));
    briefing.say(Utterance::pm("noQuestions"));
    return briefing.take();
}

}  // namespace vc::b38m
