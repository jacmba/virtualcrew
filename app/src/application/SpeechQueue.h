#pragma once

#include <deque>
#include <functional>
#include <optional>
#include <string_view>

#include "application/Settings.h"
#include "application/ports/VoicePort.h"
#include "domain/ActionPlan.h"
#include "domain/Utterance.h"

namespace vc::app {

/** What a crew member (or the flight attendant, or the dispatcher) is saying, for the UI */
struct SpokenPhrase {
    domain::Seat seat = domain::Seat::Captain;
    domain::CrewRole role = domain::CrewRole::PilotMonitoring;
    domain::PhraseId phrase;
    domain::Speaker speaker = domain::Speaker::Crew;
    domain::Channel channel = domain::Channel::Cockpit;

    /** PF, PM, FA, PA, DI or FX, see Utterance::tag */
    [[nodiscard]] std::string_view tag() const {
        if (speaker == domain::Speaker::Effect) {
            return "FX";
        }
        if (speaker == domain::Speaker::Dispatcher) {
            return "DI";
        }
        if (speaker == domain::Speaker::Attendant) {
            return channel == domain::Channel::Cabin ? "PA" : "FA";
        }
        return domain::toString(role);
    }
};

/**
 * Plays the utterances one after the other so that the crew members do not speak at the same time. The role is mapped
 * to a seat (the user is the pilot flying) and the seat to a voice. The gestures of an utterance start with it, the
 * next ones follow after their pause.
 *
 * The cabin PA (utterances of the cabin channel) has its own queue, played in parallel at the cabin volume: it never
 * makes the crew wait (`speaking`, `pending` and `acting` only concern the cockpit). The flight attendant on the
 * interphone and the door knock are in the cockpit queue, like the pilots.
 */
class SpeechQueue {
public:
    using ActionSink = std::function<void(const domain::CockpitActions&)>;

    static constexpr int DEFAULT_PAUSE_MS = 250;
    static constexpr int UNKNOWN_DURATION_MS = 1500;
    /** Pause between two phrases of the cabin channel */
    static constexpr int CABIN_PAUSE_MS = 400;

    SpeechQueue(VoicePort& voices, ActionSink executeActions);

    void enqueue(domain::Utterances utterances);
    /** Gestures without a phrase (the correction of a knob that missed its value), starting now */
    void act(const domain::Gestures& gestures, domain::TimeMs now, std::string_view seed);
    /** Drops the phrases not played yet and stops the current one */
    void clear();
    /** Starts the next phrase when the previous one is finished */
    void update(domain::TimeMs now, const Settings& settings);

    [[nodiscard]] bool speaking(domain::TimeMs now) const { return now < busyUntil_; }
    /** The cabin channel is playing a phrase or has some waiting */
    [[nodiscard]] bool cabinBusy(domain::TimeMs now) const { return now < cabinBusyUntil_ || !cabinQueue_.empty(); }
    [[nodiscard]] std::size_t pending() const { return queue_.size(); }
    /** Gestures of a phrase already started still to be performed (e.g. the flaps after the gear) */
    [[nodiscard]] bool acting() const { return !plan_.empty(); }
    /** The last phrase started, if any */
    [[nodiscard]] const std::optional<SpokenPhrase>& lastPhrase() const { return last_; }
    /** Takes the phrases started since the last call */
    std::vector<SpokenPhrase> takeStarted();

private:
    void updateCabin(domain::TimeMs now, const Settings& settings);

    VoicePort& voices_;
    ActionSink executeActions_;
    std::deque<domain::Utterance> queue_;
    domain::TimeMs busyUntil_ = 0;
    std::deque<domain::Utterance> cabinQueue_;
    domain::TimeMs cabinBusyUntil_ = 0;
    /** The gestures of the phrases started, not executed yet */
    domain::ActionPlan plan_;
    std::optional<SpokenPhrase> last_;
    std::vector<SpokenPhrase> started_;
};

}  // namespace vc::app
