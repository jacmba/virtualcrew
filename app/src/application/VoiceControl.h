#pragma once

#include <memory>
#include <string>
#include <vector>

#include "application/Settings.h"
#include "application/VoiceStatus.h"
#include "application/ports/DiagnosticLog.h"
#include "application/ports/HoldObserverPort.h"
#include "application/ports/SpeechRecognizerPort.h"

namespace vc::app {

/** What was heard and what became of it */
struct VoiceHeard {
    enum class Outcome {
        /** Recognized while muted (the user spoke to ATC, or the mute came just after): ignored */
        Muted,
        /** Recognized while the crew was speaking (the speakers heard through the microphone, or said too early) */
        CrewSpeaking,
        /** Words outside the grammar, or words of the grammar that are not one of its phrases: not for the crew */
        Unknown,
        /** The engine is not sure enough */
        LowConfidence,
        /** Understood, but it does not do anything now (a global word) */
        NoAction,
        /** Understood: it is what the primary button would do now */
        Primary,
        /** Understood: the captain asks for a briefing ("are you ready for the departure briefing?") */
        BriefingStart,
        /** The captain speaks in free dictation (a briefing): every utterance, whatever the words */
        Dictation,
    };

    std::string text;
    double confidence = 0.0;
    Outcome outcome = Outcome::Unknown;
    int endpointDelayMs = 0;
    int decodeMs = 0;

    [[nodiscard]] bool accepted() const { return outcome == Outcome::NoAction || outcome == Outcome::Primary ||
                                          outcome == Outcome::BriefingStart || outcome == Outcome::Dictation;
    }
    /** One line for the logs: text (confidence), verdict */
    [[nodiscard]] std::string describe() const;
};

/**
 * Voice recognition of the orders of the captain: the mute logic (hard mute toggled by the primary button, soft mute
 * while the push-to-talk of the ATC client is held), the grammar of what can be said now, and the verdict on what the
 * recognizer heard. Pure application logic over the SpeechRecognizerPort and the HoldObserverPort.
 *
 * The microphone is open only in Voice recognition mode and not hard muted. Soft muting keeps it open but drops the audio.
 */
class VoiceControl {
public:
    /** Below this mean word confidence an utterance is not for the crew */
    static constexpr double MIN_CONFIDENCE = 0.6;

    VoiceControl() = default;
    ~VoiceControl();
    VoiceControl(const VoiceControl&) = delete;
    VoiceControl& operator=(const VoiceControl&) = delete;

    /** The ports may be null (no recognizer built in, e.g. the unit tests of the session) */
    void attach(SpeechRecognizerPort* recognizer, HoldObserverPort* softMute, DiagnosticLog* log = nullptr);

    /** Applies the operation mode, the input device, the language and the soft mute button of the settings */
    void configure(const Settings& settings);

    /** The primary button in Voice recognition mode: mutes or unmutes the microphone */
    void toggleHardMute();

    /**
     * The phrases the captain can say now to do what the primary button does (any case, punctuation is dropped).
     * `say` is what the UIs show, the main phrase first; `alsoAccepted` are other forms that do the same ("flaps
     * thirty" for "flaps three zero"): they are in the grammar but not shown, so that the hint stays readable.
     */
    void setPrimaryPhrases(const std::vector<std::string>& say, const std::vector<std::string>& alsoAccepted = {});

    /**
     * The phrases that ask for a briefing (any case, punctuation is dropped): in the grammar next to the primary
     * ones, reported as VoiceHeard::Outcome::BriefingStart. Empty when no briefing can be started.
     */
    void setBriefingPhrases(const std::vector<std::string>& phrases);

    /**
     * Free dictation (the briefing said by the captain) instead of the grammar. What is heard is then reported as
     * VoiceHeard::Outcome::Dictation, with the same mute and crew-speaking rules.
     */
    void setDictation(bool dictation);
    [[nodiscard]] bool dictation() const { return dictation_; }

    /**
     * The crew (or the cabin) is speaking through the speakers: the microphone is deaf meanwhile, so that the crew does
     * not hear itself ("checked" of the first officer taken as the response of the captain) and an answer given before
     * the challenge is over does not count
     */
    void setCrewSpeaking(bool speaking);

    /** Takes what the recognizer heard since the last call and judges it */
    std::vector<VoiceHeard> poll();

    [[nodiscard]] bool enabled() const { return status_.enabled; }
    [[nodiscard]] const VoiceStatus& status() const { return status_; }
    [[nodiscard]] std::vector<std::string> inputDevices() const;

private:
    void onSoftMute(bool held);
    /** Drops the audio while soft muted or while the crew speaks */
    void applySuspension();
    /** Opens or closes the microphone as the mode and the hard mute say, and refreshes the status */
    void apply();
    void rebuildGrammar();
    void info(const std::string& message) const;

    SpeechRecognizerPort* recognizer_ = nullptr;
    HoldObserverPort* softMute_ = nullptr;
    DiagnosticLog* log_ = nullptr;

    VoiceStatus status_;
    std::string device_;
    std::string language_;
    ButtonBinding softMuteBinding_;
    /** What is shown (say) and, after it, the forms that are only accepted */
    std::vector<std::string> primary_;
    std::vector<std::string> shown_;
    std::vector<std::string> briefing_;
    std::vector<std::string> grammar_;
    bool dictation_ = false;
    bool crewSpeaking_ = false;
};

}  // namespace vc::app
