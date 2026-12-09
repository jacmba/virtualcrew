#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "CockpitAction.h"
#include "CrewTypes.h"
#include "LoadSheet.h"

namespace vc::domain {

/** Identifier of a phrase of the phrase catalogue (voices/phrases.json), e.g. "positiveRate" */
using PhraseId = std::string;

/** Who produces a phrase */
enum class Speaker {
    /** A pilot (the role tells which one) */
    Crew,
    /** The flight attendant, speaking on the interphone or the cabin PA (see Channel) */
    Attendant,
    /** A sound effect (door knock, chimes): the phrase is the identifier of the effect */
    Effect,
    /** The dispatcher who brings the load sheet: in the cockpit, in turn with the crew */
    Dispatcher,
};

/** How a phrase reaches its listener */
enum class Channel {
    /** In the cockpit: played in turn on the speech queue, the crew waits for it (pilots, interphone, door knock) */
    Cockpit,
    /** The cabin PA heard through the door: plays in parallel on its own channel and never makes the crew wait */
    Cabin,
};

/** A phrase said by a crew member (or by the cabin crew, see `speaker`) */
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
    Speaker speaker = Speaker::Crew;
    Channel channel = Channel::Cockpit;

    static Utterance pf(PhraseId phrase) { return {CrewRole::PilotFlying, std::move(phrase), std::nullopt, {}}; }
    static Utterance pm(PhraseId phrase) { return {CrewRole::PilotMonitoring, std::move(phrase), std::nullopt, {}}; }
    /** The flight attendant speaking to the cockpit (interphone): in turn with the crew */
    static Utterance interphone(PhraseId phrase) {
        return {CrewRole::PilotMonitoring, std::move(phrase), std::nullopt, {}, Speaker::Attendant, Channel::Cockpit};
    }
    /** The flight attendant on the cabin PA: parallel, quiet, does not make the crew wait */
    static Utterance pa(PhraseId phrase) {
        return {CrewRole::PilotMonitoring, std::move(phrase), std::nullopt, {}, Speaker::Attendant, Channel::Cabin};
    }
    /** The dispatcher speaking in the cockpit: in turn with the crew */
    static Utterance dispatcher(PhraseId phrase) {
        return {CrewRole::PilotMonitoring, std::move(phrase), std::nullopt, {}, Speaker::Dispatcher, Channel::Cockpit};
    }
    /** A sound effect heard in the cockpit (door knock, interphone chime) */
    static Utterance effect(PhraseId id) {
        return {CrewRole::PilotMonitoring, std::move(id), std::nullopt, {}, Speaker::Effect, Channel::Cockpit};
    }
    /** A sound effect of the cabin channel (PA chime) */
    static Utterance cabinEffect(PhraseId id) {
        return {CrewRole::PilotMonitoring, std::move(id), std::nullopt, {}, Speaker::Effect, Channel::Cabin};
    }

    /** Who says it, for logs: PF, PM, FA (flight attendant on the interphone), PA (cabin PA), DI (dispatcher), FX (effect) */
    [[nodiscard]] std::string_view tag() const {
        if (speaker == Speaker::Effect) {
            return "FX";
        }
        if (speaker == Speaker::Dispatcher) {
            return "DI";
        }
        if (speaker == Speaker::Attendant) {
            return channel == Channel::Cabin ? "PA" : "FA";
        }
        return toString(role);
    }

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
    /** The load sheet the dispatcher brings with his speech (shown when he starts to speak) */
    std::optional<LoadSheet> loadSheet;

    void append(CrewOutput other) {
        speech.insert(speech.end(), std::make_move_iterator(other.speech.begin()),
                      std::make_move_iterator(other.speech.end()));
        actions.insert(actions.end(), std::make_move_iterator(other.actions.begin()),
                       std::make_move_iterator(other.actions.end()));
        if (other.loadSheet) {
            loadSheet = std::move(other.loadSheet);
        }
    }
    void say(Utterance utterance) { speech.push_back(std::move(utterance)); }
    void act(CockpitActions value) { actions.insert(actions.end(), value.begin(), value.end()); }

    [[nodiscard]] bool empty() const { return speech.empty() && actions.empty() && !loadSheet; }
};

}  // namespace vc::domain
