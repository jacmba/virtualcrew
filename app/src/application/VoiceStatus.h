#pragma once

#include <string>
#include <vector>

#include "application/ports/SpeechRecognizerPort.h"

namespace vc::app {

/** Voice recognition as shown by the UIs (part of the read model) */
struct VoiceStatus {
    /** The operation mode is "Voice recognition" */
    bool enabled = false;
    /** The recognizer is installed and loaded (known even when the mode is not voice, for the settings) */
    bool available = false;
    /** Why it is not, empty if it is */
    std::string unavailableReason;
    /** The microphone is closed: the primary button toggles it, muted at start */
    bool hardMuted = true;
    /** The soft mute button is held (the user talks to ATC) */
    bool softMuted = false;
    /** What the captain can say now to do what the primary button would do, lowercase */
    std::vector<std::string> say;
    /** A briefing said by the captain (voice recognition) */
    enum class BriefingStage {
        None,
        /** The captain is briefing: free dictation until "any questions" */
        Dictating,
        /** "No questions" was said: the crew waits for "<departure|approach> briefing complete" */
        AwaitingCompletion,
    };
    BriefingStage briefingStage = BriefingStage::None;
    /** "departure" or "approach" while a briefing is in progress */
    std::string briefingName;
    /** The microphone is open but delivers no audio or only silence (None: fine, or closed) */
    MicrophoneProblem microphoneProblem = MicrophoneProblem::None;
    /** The last thing heard, with its verdict, e.g. "gear up (0.98)" */
    std::string lastHeard;

    [[nodiscard]] bool muted() const { return hardMuted || softMuted; }
    /** The crew hears the captain */
    [[nodiscard]] bool listening() const { return enabled && available && !muted(); }

    /** The warning to show for the microphone, empty if there is none */
    [[nodiscard]] std::string microphoneProblemText() const { return app::microphoneProblemText(microphoneProblem); }

    bool operator==(const VoiceStatus&) const = default;
};

}  // namespace vc::app
