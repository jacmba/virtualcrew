#pragma once

#include <deque>
#include <functional>
#include <optional>

#include "application/Settings.h"
#include "application/ports/VoicePort.h"
#include "domain/ActionPlan.h"
#include "domain/Utterance.h"

namespace vc::app {

/** What a crew member is saying, for the UI */
struct SpokenPhrase {
    domain::Seat seat = domain::Seat::Captain;
    domain::CrewRole role = domain::CrewRole::PilotMonitoring;
    domain::PhraseId phrase;
};

/**
 * Plays the utterances one after the other so that the crew members do not speak at the same time. The role is mapped
 * to a seat (the user is the pilot flying) and the seat to a voice. The gestures of an utterance start with it, the
 * next ones follow after their pause.
 */
class SpeechQueue {
public:
    using ActionSink = std::function<void(const domain::CockpitActions&)>;

    static constexpr int DEFAULT_PAUSE_MS = 250;
    static constexpr int UNKNOWN_DURATION_MS = 1500;

    SpeechQueue(VoicePort& voices, ActionSink executeActions);

    void enqueue(domain::Utterances utterances);
    /** Drops the phrases not played yet and stops the current one */
    void clear();
    /** Starts the next phrase when the previous one is finished */
    void update(domain::TimeMs now, const Settings& settings);

    [[nodiscard]] bool speaking(domain::TimeMs now) const { return now < busyUntil_; }
    [[nodiscard]] std::size_t pending() const { return queue_.size(); }
    /** Gestures of a phrase already started still to be performed (e.g. the flaps after the gear) */
    [[nodiscard]] bool acting() const { return !plan_.empty(); }
    /** The last phrase started, if any */
    [[nodiscard]] const std::optional<SpokenPhrase>& lastPhrase() const { return last_; }
    /** Takes the phrases started since the last call */
    std::vector<SpokenPhrase> takeStarted();

private:
    VoicePort& voices_;
    ActionSink executeActions_;
    std::deque<domain::Utterance> queue_;
    domain::TimeMs busyUntil_ = 0;
    /** The gestures of the phrases started, not executed yet */
    domain::ActionPlan plan_;
    std::optional<SpokenPhrase> last_;
    std::vector<SpokenPhrase> started_;
};

}  // namespace vc::app
