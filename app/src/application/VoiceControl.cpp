#include "application/VoiceControl.h"

#include <algorithm>
#include <cstdio>

#include "application/voice/SpeechText.h"
#include "application/voice/VoiceTestGrammar.h"

namespace vc::app {

std::string VoiceHeard::describe() const {
    const char* verdict = "";
    switch (outcome) {
        case Outcome::Muted: verdict = "ignored, muted"; break;
        case Outcome::CrewSpeaking: verdict = "ignored, the crew was speaking"; break;
        case Outcome::Unknown: verdict = "rejected, not a phrase of the grammar"; break;
        case Outcome::LowConfidence: verdict = "rejected, low confidence"; break;
        case Outcome::NoAction: verdict = "accepted, no action now"; break;
        case Outcome::Primary: verdict = "accepted, primary action"; break;
        case Outcome::BriefingStart: verdict = "accepted, briefing requested"; break;
        case Outcome::Dictation: verdict = "dictation"; break;
    }
    char confidenceText[16];
    std::snprintf(confidenceText, sizeof confidenceText, "%.2f", confidence);
    return "\"" + text + "\" (" + confidenceText + "), " + verdict + " [" + std::to_string(endpointDelayMs) +
           " ms end of speech to result, " + std::to_string(decodeMs) + " ms decoding]";
}

VoiceControl::~VoiceControl() {
    if (recognizer_ != nullptr && recognizer_->running()) {
        recognizer_->stop();
    }
    if (softMute_ != nullptr) {
        softMute_->setHandler({});
    }
}

void VoiceControl::attach(SpeechRecognizerPort* recognizer, HoldObserverPort* softMute, DiagnosticLog* log) {
    recognizer_ = recognizer;
    softMute_ = softMute;
    log_ = log;
    if (recognizer_ != nullptr && !language_.empty()) {
        recognizer_->setLanguage(language_);
    }
    if (softMute_ != nullptr) {
        softMute_->setHandler([this](bool held) { onSoftMute(held); });
    }
    apply();
}

void VoiceControl::info(const std::string& message) const {
    if (log_ != nullptr) {
        log_->info(message);
    }
}

void VoiceControl::configure(const Settings& settings) {
    const bool enabled = settings.operationMode == OperationMode::VoiceRecognition;
    const bool restart = enabled && (settings.audioInputDevice != device_ || settings.voiceLanguage != language_);
    if (!enabled) {
        status_.hardMuted = true;  // the next time the mode is switched on, the app does not listen until asked to
        status_.softMuted = false;
        primary_.clear();
        shown_.clear();
        grammar_.clear();
        briefing_.clear();
        status_.say.clear();
        setDictation(false);
    }
    status_.enabled = enabled;
    device_ = settings.audioInputDevice;
    if (recognizer_ != nullptr && settings.voiceLanguage != language_) {
        recognizer_->setLanguage(settings.voiceLanguage);
    }
    language_ = settings.voiceLanguage;
    softMuteBinding_ = settings.softMuteButton;
    if (softMute_ != nullptr) {
        softMute_->bind(enabled ? softMuteBinding_ : ButtonBinding{});
    }
    if (restart && recognizer_ != nullptr && recognizer_->running()) {
        recognizer_->stop();  // apply() opens it again on the new device
    }
    apply();
}

void VoiceControl::toggleHardMute() {
    status_.hardMuted = !status_.hardMuted;
    info(status_.hardMuted ? "Voice: microphone muted (primary button)" : "Voice: microphone on (primary button)");
    apply();
}

void VoiceControl::onSoftMute(bool held) {
    status_.softMuted = held;
    applySuspension();
    info(held ? "Voice: soft mute on" : "Voice: soft mute off");
}

void VoiceControl::setCrewSpeaking(bool speaking) {
    if (speaking == crewSpeaking_) {
        return;
    }
    crewSpeaking_ = speaking;
    applySuspension();
}

void VoiceControl::applySuspension() {
    if (recognizer_ != nullptr) {
        recognizer_->setSuspended(status_.softMuted || crewSpeaking_);
    }
}

void VoiceControl::apply() {
    status_.available = recognizer_ != nullptr && recognizer_->available();
    status_.unavailableReason = recognizer_ == nullptr ? "no speech recognizer in this build"
                                : status_.available   ? std::string()
                                                      : recognizer_->unavailableReason();
    if (recognizer_ == nullptr) {
        return;
    }
    const bool wanted = status_.enabled && status_.available && !status_.hardMuted;
    if (wanted && !recognizer_->running()) {
        rebuildGrammar();
        recognizer_->setSuspended(status_.softMuted || crewSpeaking_);
        recognizer_->setDictation(dictation_);
        recognizer_->start(device_);
        info("Voice: listening on " + (device_.empty() ? std::string("the default input device") : device_));
    } else if (!wanted && recognizer_->running()) {
        recognizer_->stop();
        info("Voice: microphone closed");
    }
}

void VoiceControl::setPrimaryPhrases(const std::vector<std::string>& say, const std::vector<std::string>& alsoAccepted) {
    std::vector<std::string> shown;
    std::vector<std::string> normalized;
    const auto add = [&normalized](const std::vector<std::string>& phrases, std::vector<std::string>* shownList) {
        for (const auto& phrase : phrases) {
            auto text = normalizeSpeech(phrase);
            if (text.empty()) {
                continue;
            }
            if (std::find(normalized.begin(), normalized.end(), text) == normalized.end()) {
                normalized.push_back(text);
                if (shownList != nullptr) {
                    shownList->push_back(std::move(text));
                }
            }
        }
    };
    add(say, &shown);
    add(alsoAccepted, nullptr);
    if (normalized == primary_ && shown == shown_) {
        return;
    }
    primary_ = std::move(normalized);
    shown_ = shown;
    status_.say = std::move(shown);
    rebuildGrammar();
}

void VoiceControl::setBriefingPhrases(const std::vector<std::string>& phrases) {
    std::vector<std::string> normalized;
    for (const auto& phrase : phrases) {
        auto text = normalizeSpeech(phrase);
        if (!text.empty() && std::find(normalized.begin(), normalized.end(), text) == normalized.end()) {
            normalized.push_back(std::move(text));
        }
    }
    if (normalized == briefing_) {
        return;
    }
    briefing_ = std::move(normalized);
    rebuildGrammar();
}

void VoiceControl::setDictation(bool dictation) {
    if (dictation == dictation_) {
        return;
    }
    dictation_ = dictation;
    if (recognizer_ != nullptr) {
        recognizer_->setDictation(dictation);
    }
}

void VoiceControl::rebuildGrammar() {
    std::vector<std::string> grammar = primary_;
    for (const auto& phrase : briefing_) {
        if (std::find(grammar.begin(), grammar.end(), phrase) == grammar.end()) {
            grammar.push_back(phrase);
        }
    }
    for (const auto& phrase : globalVoicePhrases()) {
        if (std::find(grammar.begin(), grammar.end(), phrase) == grammar.end()) {
            grammar.push_back(phrase);
        }
    }
    if (grammar == grammar_) {
        return;
    }
    grammar_ = std::move(grammar);
    if (recognizer_ != nullptr) {
        recognizer_->setGrammar(grammar_);
    }
}

std::vector<VoiceHeard> VoiceControl::poll() {
    std::vector<VoiceHeard> heard;
    if (recognizer_ == nullptr) {
        return heard;
    }
    for (auto& result : recognizer_->takeResults()) {
        VoiceHeard item;
        item.text = std::move(result.text);
        item.confidence = result.confidence;
        item.endpointDelayMs = result.endpointDelayMs;
        item.decodeMs = result.decodeMs;
        if (!status_.listening()) {
            item.outcome = VoiceHeard::Outcome::Muted;
        } else if (crewSpeaking_) {
            item.outcome = VoiceHeard::Outcome::CrewSpeaking;  // decoded just before the audio was cut off
        } else if (dictation_) {
            item.outcome = VoiceHeard::Outcome::Dictation;  // free speech: the words and their confidence do not matter
        } else if (result.unknownWords) {
            item.outcome = VoiceHeard::Outcome::Unknown;
        } else if (item.confidence < MIN_CONFIDENCE) {
            item.outcome = VoiceHeard::Outcome::LowConfidence;
        } else if (std::find(primary_.begin(), primary_.end(), item.text) != primary_.end()) {
            item.outcome = VoiceHeard::Outcome::Primary;
        } else if (std::find(briefing_.begin(), briefing_.end(), item.text) != briefing_.end()) {
            item.outcome = VoiceHeard::Outcome::BriefingStart;
        } else if (std::find(globalVoicePhrases().begin(), globalVoicePhrases().end(), item.text) !=
                   globalVoicePhrases().end()) {
            item.outcome = VoiceHeard::Outcome::NoAction;
        } else {
            // the engine may string the words of the grammar together in an order that is not a phrase of it
            item.outcome = VoiceHeard::Outcome::Unknown;
        }
        status_.lastHeard = item.describe();
        info("Voice: heard " + item.describe());
        heard.push_back(std::move(item));
    }
    return heard;
}

std::vector<std::string> VoiceControl::inputDevices() const {
    return recognizer_ != nullptr ? recognizer_->inputDevices() : std::vector<std::string>{};
}

}  // namespace vc::app
