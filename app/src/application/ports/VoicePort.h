#pragma once

#include <optional>
#include <string>

#include "domain/Utterance.h"

namespace vc::app {

/** Plays the recorded phrases (driven port). A voice is a set of recordings, e.g. "male", "female". */
class VoicePort {
public:
    virtual ~VoicePort() = default;

    virtual void play(const std::string& voice, const domain::PhraseId& phrase) = 0;

    /** Duration of the recording in milliseconds, nullopt if the phrase is not recorded for this voice */
    [[nodiscard]] virtual std::optional<int> durationMs(const std::string& voice,
                                                        const domain::PhraseId& phrase) const = 0;

    /** Written text of a phrase (for the log), nullopt if unknown */
    [[nodiscard]] virtual std::optional<std::string> text(const domain::PhraseId& phrase) const {
        (void)phrase;
        return std::nullopt;
    }

    virtual void stop() = 0;

    /** 0 to 1 */
    virtual void setVolume(double volume) = 0;
};

}  // namespace vc::app
