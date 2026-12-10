#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include <QString>

namespace vc::infra {

/**
 * Sample rate conversion of mono audio with a windowed sinc filter, streaming: feed the chunks as they come, the
 * output follows. 22.05 kHz recordings and 44.1/48 kHz microphones become the 16 kHz the engine wants.
 */
class Resampler {
public:
    Resampler(int fromRate, int toRate);

    /** Converts a chunk; the end of the previous chunk is remembered */
    std::vector<std::int16_t> process(const std::int16_t* samples, std::size_t count);
    /** Output for the samples still held back (call at the end of a stream) */
    std::vector<std::int16_t> flush();

private:
    static constexpr int HALF_TAPS = 16;

    void produce(std::vector<std::int16_t>& out, bool final);

    double step_;
    double cutoff_;
    double position_ = 0.0;
    std::vector<float> input_;
};

/** Mono 16 bit PCM */
struct PcmAudio {
    int sampleRate = 0;
    std::vector<std::int16_t> samples;

    [[nodiscard]] double seconds() const { return sampleRate > 0 ? static_cast<double>(samples.size()) / sampleRate : 0.0; }
};

/** Reads a PCM WAV file (8, 16, 24 or 32 bit integer, or 32 bit float; any channels, mixed down to mono) */
[[nodiscard]] std::optional<PcmAudio> readWav(const QString& path, QString* error = nullptr);

/** The audio at `rate` (a copy if it has it already) */
[[nodiscard]] PcmAudio resampled(const PcmAudio& audio, int rate);

}  // namespace vc::infra
