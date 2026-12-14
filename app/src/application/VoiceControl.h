#pragma once

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "application/Settings.h"
#include "application/VoiceLanguage.h"
#include "application/VoiceStatus.h"
#include "application/ports/DiagnosticLog.h"
#include "application/ports/HoldObserverPort.h"
#include "application/ports/SpeechRecognizerPort.h"
#include "application/voice/SpeechWords.h"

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
        /** Understood: an order of the autopilot panel (FCU/MCP), `text` is what was said */
        Order,
        /**
         * Understood: a command of the approach the captain gives without the crew offering it (go around, continue at the
         * minimums, the gear down), `text` is the phrase as it was given to setCommandPhrases()
         */
        Command,
    };

    std::string text;
    double confidence = 0.0;
    Outcome outcome = Outcome::Unknown;
    int endpointDelayMs = 0;
    int decodeMs = 0;

    [[nodiscard]] bool accepted() const { return outcome == Outcome::NoAction || outcome == Outcome::Primary ||
                                          outcome == Outcome::BriefingStart || outcome == Outcome::Dictation ||
                                          outcome == Outcome::Order || outcome == Outcome::Command;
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

    /**
     * Applies the operation mode, the input device, the language and the soft mute button of the settings. Voice
     * recognition mode with a voice language the recognition does not know works as Button mode
     * (voiceRecognitionAvailable()), logged once.
     */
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
     * The same with the language of the model that listens for each phrase (empty: the voice language): the Spanish
     * voice says its checklists in English. A phrase that is not `recognized` is only shown. What is heard is judged
     * against the phrases of the language of the model that heard it.
     */
    void setPrimaryPhrases(const std::vector<RecognizedPhrase>& say, const std::vector<RecognizedPhrase>& alsoAccepted);

    /**
     * The phrases that ask for a briefing (any case, punctuation is dropped): in the grammar next to the primary
     * ones, reported as VoiceHeard::Outcome::BriefingStart with the text of the phrase. Empty when no briefing can be
     * started.
     */
    void setBriefingPhrases(const std::vector<RecognizedPhrase>& phrases);

    /**
     * The commands the captain can give now besides what the primary button does (any case, punctuation is dropped):
     * "go around, flaps", "continue", "gear down". In the grammar next to the primary ones, reported as
     * VoiceHeard::Outcome::Command with the text of the phrase; a phrase that is also a primary one is the primary.
     */
    void setCommandPhrases(const std::vector<RecognizedPhrase>& phrases);

    /**
     * The orders of the autopilot panel the captain can say (any case, punctuation is dropped): in the grammar of their
     * models next to the others, reported as VoiceHeard::Outcome::Order with the text as it was said. Only exact
     * phrases count, however the engine of the language drops words: a number must not lose a digit. A long list (a
     * few thousand phrases): hand it over when it changes, not at every tick.
     */
    void setOrderPhrases(const std::vector<RecognizedPhrase>& phrases, const std::string& key = {});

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

    /** A phrase the captain can say: its text, the way the model of its language is asked for it, and that language */
    struct Entry {
        std::string text;
        std::string spelled;
        std::string language;
        bool operator==(const Entry&) const = default;
    };
    /** The language of the voice: the models of the phrases without language, and the dictation */
    [[nodiscard]] std::string defaultLanguage() const { return language_.empty() ? "en" : language_; }
    [[nodiscard]] Entry makeEntry(const RecognizedPhrase& phrase) const;
    /**
     * The phrase the model of `language` heard: the primary ones first, then the briefing ones and the global ones. An
     * exact one, or for the languages whose engine drops words (allowsPartialMatch) the only phrase of which the
     * words are a part, in order, at least two words and half of them. An order of the panel (exact, after the exact
     * phrases and before the partial ones) is returned in `order`, with the outcome Order, and the result is null.
     */
    [[nodiscard]] const Entry* find(const std::string& heard, const std::string& language,
                                    VoiceHeard::Outcome* outcome, const std::string** order = nullptr) const;

    SpeechRecognizerPort* recognizer_ = nullptr;
    HoldObserverPort* softMute_ = nullptr;
    DiagnosticLog* log_ = nullptr;

    VoiceStatus status_;
    std::string device_;
    std::string language_;
    /** The "only in English" notice of configure() has been logged */
    bool warnedLanguage_ = false;
    ButtonBinding softMuteBinding_;
    /** What is shown (say) and, after it, the forms that are only accepted */
    std::vector<Entry> primary_;
    std::vector<std::string> shown_;
    std::vector<Entry> briefing_;
    std::vector<Entry> commands_;
    std::vector<Entry> global_;
    /** The orders of the panel by language of the model: what the model is asked for -> the text of the order */
    std::map<std::string, std::unordered_map<std::string, std::string>> orders_;
    /** Identity of the phrases `orders_` was built from (a long list: it is not built again for the same key) */
    std::string ordersKey_;
    GrammarByLanguage grammar_;
    bool dictation_ = false;
    bool crewSpeaking_ = false;
};

}  // namespace vc::app
