#pragma once

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

#include "domain/Utterance.h"

namespace vc::app {

/**
 * "Voice" of the sound effects (door knock, chimes): recordings shared by all the languages
 * (voices/common/effects/vcrew_effect_<snake>.wav)
 */
inline constexpr const char* EFFECTS_VOICE = "effects";

/** Speaking rate used to estimate the duration of a phrase without recording, in words per minute */
inline constexpr int ESTIMATED_WORDS_PER_MINUTE = 150;

/** How long a text takes to be read at ESTIMATED_WORDS_PER_MINUTE (at least half a second), in milliseconds */
inline int estimatedSpeechMs(const std::string& text) {
    int words = 0;
    bool inWord = false;
    for (const char c : text) {
        const bool space = std::isspace(static_cast<unsigned char>(c)) != 0;
        if (!space && !inWord) {
            ++words;
        }
        inWord = !space;
    }
    return std::max(500, words * 60000 / ESTIMATED_WORDS_PER_MINUTE);
}

/**
 * Plays the recorded phrases (driven port). A voice is a set of recordings, e.g. "male", "female", the flight
 * attendant "attendant-female"; EFFECTS_VOICE is the set of the sound effects.
 *
 * A missing recording is not an error: it is silent and lasts as long as the text takes to be read (see durationMs),
 * so the timing of the crew does not change.
 */
class VoicePort {
public:
    virtual ~VoicePort() = default;

    /** Plays on the cockpit channel, replacing the phrase being played on it */
    virtual void play(const std::string& voice, const domain::PhraseId& phrase) = 0;

    /**
     * Plays on the cabin channel (PA heard through the cockpit door): independent of the cockpit channel, at the cabin
     * volume. Replaces the phrase being played on the cabin channel.
     */
    virtual void playCabin(const std::string& voice, const domain::PhraseId& phrase) = 0;

    /**
     * Duration of the recording in milliseconds. A phrase of the catalogue whose recording is missing lasts as long as
     * its text takes to be read (about 150 words per minute), a sound effect as long as the catalogue says; nullopt for
     * a phrase the catalogue does not know.
     */
    [[nodiscard]] virtual std::optional<int> durationMs(const std::string& voice,
                                                        const domain::PhraseId& phrase) const = 0;

    /** Written text of a phrase (for the log), nullopt if unknown */
    [[nodiscard]] virtual std::optional<std::string> text(const domain::PhraseId& phrase) const {
        (void)phrase;
        return std::nullopt;
    }

    /**
     * Language of the speech recognition model that listens for the phrase, e.g. "en", "es": the "recognize" of its line
     * in the catalogue (the checklists of the Spanish voice are English with a Spanish accent), or the language of the
     * catalogue. Empty if not known.
     */
    [[nodiscard]] virtual std::string recognitionLanguage(const domain::PhraseId& phrase) const {
        (void)phrase;
        return {};
    }

    /**
     * Language of the recordings and texts, e.g. "en". A language that is not available falls back to "en".
     * Applies to the next phrase; the default implementation ignores it.
     */
    virtual void setLanguage(const std::string& language) { (void)language; }

    virtual void stop() = 0;

    /** 0 to 1 */
    virtual void setVolume(double volume) = 0;

    /** Volume of the cabin channel relative to the volume, 0 to 1 */
    virtual void setCabinVolume(double volume) = 0;
};

}  // namespace vc::app
