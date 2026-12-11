#include "SpeechQueue.h"

namespace vc::app {

using domain::CrewRole;

SpeechQueue::SpeechQueue(VoicePort& voices, ActionSink executeActions)
    : voices_(voices), executeActions_(std::move(executeActions)) {}

void SpeechQueue::enqueue(domain::Utterances utterances) {
    for (auto& utterance : utterances) {
        (utterance.channel == domain::Channel::Cabin ? cabinQueue_ : queue_).push_back(std::move(utterance));
    }
}

void SpeechQueue::act(const domain::Gestures& gestures, domain::TimeMs now, std::string_view seed) {
    if (gestures.empty()) {
        return;
    }
    plan_.add(domain::ActionPlan::of(gestures, now, domain::seedOf(seed)));
    if (auto due = plan_.takeDue(now); !due.empty() && executeActions_) {
        executeActions_(due);
    }
}

void SpeechQueue::clear() {
    queue_.clear();
    cabinQueue_.clear();
    plan_.clear();
    voices_.stop();
    busyUntil_ = 0;
    cabinBusyUntil_ = 0;
}

void SpeechQueue::updateCabin(domain::TimeMs now, const Settings& settings) {
    if (now < cabinBusyUntil_ || cabinQueue_.empty()) {
        return;
    }
    domain::Utterance utterance = std::move(cabinQueue_.front());
    cabinQueue_.pop_front();

    const std::string voice =
        utterance.speaker == domain::Speaker::Effect ? std::string(EFFECTS_VOICE) : settings.attendantVoiceName();
    voices_.playCabin(voice, utterance.phrase);
    const int duration = voices_.durationMs(voice, utterance.phrase).value_or(UNKNOWN_DURATION_MS);
    cabinBusyUntil_ = now + duration + utterance.pauseAfterMs.value_or(CABIN_PAUSE_MS);

    SpokenPhrase spoken;
    spoken.seat = settings.virtualSeat();
    spoken.role = utterance.role;
    spoken.phrase = utterance.phrase;
    spoken.speaker = utterance.speaker;
    spoken.channel = utterance.channel;
    started_.push_back(std::move(spoken));
}

void SpeechQueue::update(domain::TimeMs now, const Settings& settings) {
    updateCabin(now, settings);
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
    std::string voice;
    switch (utterance.speaker) {
        case domain::Speaker::Effect: voice = EFFECTS_VOICE; break;
        case domain::Speaker::Attendant: voice = settings.attendantVoiceName(); break;
        case domain::Speaker::Dispatcher: voice = Settings::dispatcherVoiceName(); break;
        case domain::Speaker::Crew: voice = settings.voiceOf(seat); break;
    }
    voices_.play(voice, utterance.phrase);

    const int duration = voices_.durationMs(voice, utterance.phrase).value_or(UNKNOWN_DURATION_MS);
    busyUntil_ = now + duration + utterance.pauseAfterMs.value_or(DEFAULT_PAUSE_MS);

    last_ = SpokenPhrase{seat, utterance.role, utterance.phrase, utterance.speaker, utterance.channel};
    started_.push_back(*last_);
}

std::vector<SpokenPhrase> SpeechQueue::takeStarted() {
    std::vector<SpokenPhrase> started;
    started.swap(started_);
    return started;
}

}  // namespace vc::app
