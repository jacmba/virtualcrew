#pragma once

#include <vector>

#include "application/ports/SpeechRecognizerPort.h"
#include "infrastructure/speech/MultiDecoder.h"
#include "infrastructure/speech/PcmConverter.h"
#include "infrastructure/speech/VoskDecoder.h"

namespace vc::infra {

/** What the decoder made of a piece of audio, and how long it took */
struct OfflineReport {
    std::vector<app::SpeechResult> results;
    double audioSeconds = 0.0;
    /** Wall-clock time spent decoding the whole audio */
    double decodeSeconds = 0.0;
};

/**
 * Feeds audio to a decoder as a microphone would: chunks of `chunkMs`, after `leadSilenceMs` of silence and followed by
 * `tailSilenceMs` of silence, so that the engine closes the utterance by itself. The audio is converted to 16 kHz.
 * Used by the tests and `virtualcrew-testbench --listen-file`.
 */
OfflineReport feedOffline(VoskDecoder& decoder, const PcmAudio& audio, int leadSilenceMs = 300, int tailSilenceMs = 1500,
                          int chunkMs = 100);
/** The same for the models of several languages listening to the same audio */
OfflineReport feedOffline(MultiDecoder& decoder, const PcmAudio& audio, int leadSilenceMs = 300, int tailSilenceMs = 1500,
                          int chunkMs = 100);

}  // namespace vc::infra
