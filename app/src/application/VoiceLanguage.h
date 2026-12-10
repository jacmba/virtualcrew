#pragma once

#include <string>
#include <vector>

namespace vc::app {

/** Language of the crew voices found in the voices folder: voices/<code>/phrases.json and its voice folders */
struct VoiceLanguage {
    /** Folder name, e.g. "en" */
    std::string code;
    /** Readable name, e.g. "English" */
    std::string name;
    /** Voices recorded in this language, e.g. "male", "female" */
    std::vector<std::string> voices;

    bool operator==(const VoiceLanguage&) const = default;
};

/** Language used when the stored one is not available */
inline constexpr const char* DEFAULT_VOICE_LANGUAGE = "en";

/**
 * The voice languages the speech recognition knows (English, Spanish): the words the captain says and the models it
 * listens with. Another language works as Button mode. Whether the models are installed is the business of the
 * recognizer (SpeechRecognizerPort::available).
 */
inline bool voiceRecognitionAvailable(const std::string& language) {
    return language == DEFAULT_VOICE_LANGUAGE || language == "es";
}

}  // namespace vc::app
