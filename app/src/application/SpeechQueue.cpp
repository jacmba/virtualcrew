#include "SpeechQueue.h"

namespace vc::app {

using domain::CrewRole;

SpeechQueue::SpeechQueue(VoicePort& voices, ActionSink executeActions)
    : voices_(voices), executeActions_(std::move(executeActions)) {}

void SpeechQueue::enqueue(domain::Utterances utterances) {
    for (auto& utterance : utterances) {
        queue_.push_back(std::move(utterance));
    }
}

void SpeechQueue::clear() {
    queue_.clear();
    plan_.clear();
    voices_.stop();
    busyUntil_ = 0;
}

void SpeechQueue::update(domain::TimeMs now, const Settings& settings) {
    // the later gestures of a phrase, while the crew member goes on speaking or not
    if (auto due = plan_.takeDue(now); !due.empty() && executeActions_) {
        executeActions_(due);
    }
    if (now < busyUntil_ || queue_.empty()) {
        return;
    }

    domain::Utterance utterance = std::move(queue_.front());
    queue_.pop_front();

    if (!utterance.actions.empty()) {
        plan_.add(domain::ActionPlan::of(utterance.actions, now, domain::seedOf(utterance.phrase)));
        if (auto due = plan_.takeDue(now); !due.empty() && executeActions_) {
            executeActions_(due);
        }
    }

    const domain::Seat seat =
        utterance.role == CrewRole::PilotFlying ? settings.userSeat : settings.virtualSeat();
    const std::string& voice = settings.voiceOf(seat);
    voices_.play(voice, utterance.phrase);

    const int duration = voices_.durationMs(voice, utterance.phrase).value_or(UNKNOWN_DURATION_MS);
    busyUntil_ = now + duration + utterance.pauseAfterMs.value_or(DEFAULT_PAUSE_MS);

    last_ = SpokenPhrase{seat, utterance.role, utterance.phrase};
    started_.push_back(*last_);
}

std::vector<SpokenPhrase> SpeechQueue::takeStarted() {
    std::vector<SpokenPhrase> started;
    started.swap(started_);
    return started;
}

}  // namespace vc::app
