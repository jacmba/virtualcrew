#pragma once

#include <string>
#include <vector>

namespace vc::app {

/** What the speech recognizer understood from one utterance of the user */
struct SpeechResult {
    /** Lowercase words separated by one space; "[unk]" stands for a word outside the grammar */
    std::string text;
    /** 0 to 1: mean confidence of the words, as measured by the engine */
    double confidence = 0.0;
    /** The engine heard something that is not in the grammar */
    bool unknownWords = false;
    /** Silence needed after the last word until the engine closed the utterance, in milliseconds (audio time) */
    int endpointDelayMs = 0;
    /** Time the engine took to decode the last chunk of audio, in milliseconds */
    int decodeMs = 0;
};

/**
 * Recognizes the phrases of a grammar in the speech of the user, offline (driven port). The microphone is listened to
 * between start() and stop() only. All the calls are made from the thread of the session; the engine and the audio
 * capture work on a thread of their own and never block it.
 */
class SpeechRecognizerPort {
public:
    virtual ~SpeechRecognizerPort() = default;

    /** The engine and the model of the language are installed and loaded */
    [[nodiscard]] virtual bool available() const = 0;
    /** Why it is not available, e.g. "model not found in ...", empty if it is */
    [[nodiscard]] virtual std::string unavailableReason() const = 0;
    /** Names of the audio input devices; the first one is not necessarily the default */
    [[nodiscard]] virtual std::vector<std::string> inputDevices() const = 0;

    /** Language of the model, e.g. "en"; applies to the next start() */
    virtual void setLanguage(const std::string& language) { (void)language; }
    /** The phrases the engine listens for (lowercase words); everything else is reported as unknown words */
    virtual void setGrammar(const std::vector<std::string>& phrases) = 0;

    /**
     * Free dictation instead of the grammar: the engine reports whatever it understands with its language model (the
     * briefing said by the captain). The grammar is kept for when the dictation ends. Default: not supported.
     */
    virtual void setDictation(bool dictation) { (void)dictation; }

    /** Opens the microphone (empty name: the system default) and starts listening */
    virtual void start(const std::string& inputDevice) = 0;
    /** Closes the microphone */
    virtual void stop() = 0;
    [[nodiscard]] virtual bool running() const = 0;
    /**
     * While suspended the audio is dropped (and what was said before is forgotten): the microphone stays open but
     * nothing is recognized. Used for the soft mute, which must act at once.
     */
    virtual void setSuspended(bool suspended) = 0;

    /** What was recognized since the last call, in order */
    [[nodiscard]] virtual std::vector<SpeechResult> takeResults() = 0;
};

}  // namespace vc::app
