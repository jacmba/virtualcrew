#include "infrastructure/speech/OfflineFeed.h"

#include <algorithm>
#include <chrono>

namespace vc::infra {

namespace {

template <typename Decoder>
OfflineReport feed(Decoder& decoder, const PcmAudio& audio, int leadSilenceMs, int tailSilenceMs, int chunkMs) {
    const PcmAudio pcm = resampled(audio, VoskDecoder::SAMPLE_RATE);
    std::vector<std::int16_t> samples(static_cast<std::size_t>(VoskDecoder::SAMPLE_RATE) * leadSilenceMs / 1000, 0);
    samples.insert(samples.end(), pcm.samples.begin(), pcm.samples.end());
    samples.insert(samples.end(), static_cast<std::size_t>(VoskDecoder::SAMPLE_RATE) * tailSilenceMs / 1000, 0);

    OfflineReport report;
    report.audioSeconds = static_cast<double>(samples.size()) / VoskDecoder::SAMPLE_RATE;
    decoder.reset();
    const auto chunk = static_cast<std::size_t>(VoskDecoder::SAMPLE_RATE) * chunkMs / 1000;
    const auto begin = std::chrono::steady_clock::now();
    for (std::size_t at = 0; at < samples.size(); at += chunk) {
        const std::size_t count = std::min(chunk, samples.size() - at);
        if (auto result = decoder.accept(samples.data() + at, count)) {
            report.results.push_back(std::move(*result));
        }
    }
    if (auto last = decoder.finish()) {
        report.results.push_back(std::move(*last));  // the engine did not close the utterance by itself
    }
    report.decodeSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    return report;
}

}  // namespace

OfflineReport feedOffline(VoskDecoder& decoder, const PcmAudio& audio, int leadSilenceMs, int tailSilenceMs, int chunkMs) {
    return feed(decoder, audio, leadSilenceMs, tailSilenceMs, chunkMs);
}

OfflineReport feedOffline(MultiDecoder& decoder, const PcmAudio& audio, int leadSilenceMs, int tailSilenceMs, int chunkMs) {
    return feed(decoder, audio, leadSilenceMs, tailSilenceMs, chunkMs);
}

}  // namespace vc::infra
