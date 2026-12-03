#pragma once

#include <optional>
#include <string>
#include <vector>

#include "CockpitAction.h"
#include "CrewTypes.h"

namespace vc::domain {

/** Identifier of a phrase of the phrase catalogue (voices/phrases.json), e.g. "positiveRate" */
using PhraseId = std::string;

/** A phrase said by a crew member */
struct Utterance {
    CrewRole role = CrewRole::PilotMonitoring;
    PhraseId phrase;
    /**
     * Pause after the phrase, in milliseconds, the default pause if not defined. A short pause chains the parts of a
     * composed sentence, e.g. "engine" "two" "stable".
     */
    std::optional<int> pauseAfterMs;
    /**
     * Gestures starting with the phrase, e.g. the pilot monitoring moves the gear lever saying "gear up" (the next
     * gestures follow after their pause)
     */
    Gestures actions;

    static Utterance pf(PhraseId phrase) { return {CrewRole::PilotFlying, std::move(phrase), std::nullopt, {}}; }
    static Utterance pm(PhraseId phrase) { return {CrewRole::PilotMonitoring, std::move(phrase), std::nullopt, {}}; }

    Utterance&& withActions(Gestures value) && {
        actions = std::move(value);
        return std::move(*this);
    }
    Utterance&& withPause(int ms) && {
        pauseAfterMs = ms;
        return std::move(*this);
    }
};

using Utterances = std::vector<Utterance>;

/** What the crew says and does as a result of an update or an input */
struct CrewOutput {
    Utterances speech;
    /** Actions executed immediately, independently of the speech */
    CockpitActions actions;

    void append(CrewOutput other) {
        speech.insert(speech.end(), std::make_move_iterator(other.speech.begin()),
                      std::make_move_iterator(other.speech.end()));
        actions.insert(actions.end(), std::make_move_iterator(other.actions.begin()),
                       std::make_move_iterator(other.actions.end()));
    }
    void say(Utterance utterance) { speech.push_back(std::move(utterance)); }
    void act(CockpitActions value) { actions.insert(actions.end(), value.begin(), value.end()); }

    [[nodiscard]] bool empty() const { return speech.empty() && actions.empty(); }
};

}  // namespace vc::domain
