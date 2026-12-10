#include "infrastructure/speech/PcmConverter.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QFile>

namespace vc::infra {

namespace {

constexpr double PI = 3.14159265358979323846;

double sinc(double x) {
    return std::abs(x) < 1e-9 ? 1.0 : std::sin(PI * x) / (PI * x);
}

std::int16_t clip(double value) {
    return static_cast<std::int16_t>(std::clamp(std::lround(value), -32768L, 32767L));
}

quint32 le32(const char* p) {
    quint32 v;
    std::memcpy(&v, p, 4);
    return v;
}
quint16 le16(const char* p) {
    quint16 v;
    std::memcpy(&v, p, 2);
    return v;
}

}  // namespace

Resampler::Resampler(int fromRate, int toRate)
    : step_(static_cast<double>(fromRate) / toRate), cutoff_(std::min(1.0, static_cast<double>(toRate) / fromRate)) {
    // History of silence before the first sample so that the filter can be centred on it
    input_.assign(HALF_TAPS, 0.0f);
    position_ = HALF_TAPS;
}

void Resampler::produce(std::vector<std::int16_t>& out, bool final) {
    // an output sample needs HALF_TAPS samples after its position
    while (position_ + HALF_TAPS < static_cast<double>(input_.size()) || (final && position_ < static_cast<double>(input_.size()))) {
        const auto centre = static_cast<long>(std::floor(position_));
        double sum = 0.0;
        for (long k = centre - HALF_TAPS + 1; k <= centre + HALF_TAPS; ++k) {
            if (k < 0 || k >= static_cast<long>(input_.size())) {
                continue;
            }
            const double x = position_ - static_cast<double>(k);
            const double window = 0.5 + 0.5 * std::cos(PI * x / (HALF_TAPS + 1));  // Hann
            sum += input_[static_cast<std::size_t>(k)] * cutoff_ * sinc(cutoff_ * x) * window;
        }
        out.push_back(clip(sum));
        position_ += step_;
    }
    // drop what the filter will not need again
    const auto keepFrom = static_cast<long>(std::floor(position_)) - HALF_TAPS;
    if (keepFrom > 1024) {
        input_.erase(input_.begin(), input_.begin() + keepFrom);
        position_ -= static_cast<double>(keepFrom);
    }
}

std::vector<std::int16_t> Resampler::process(const std::int16_t* samples, std::size_t count) {
    std::vector<std::int16_t> out;
    input_.insert(input_.end(), samples, samples + count);
    produce(out, false);
    return out;
}

std::vector<std::int16_t> Resampler::flush() {
    std::vector<std::int16_t> out;
    input_.insert(input_.end(), HALF_TAPS, 0.0f);  // silence after the last sample
    produce(out, false);
    return out;
}

std::optional<PcmAudio> readWav(const QString& path, QString* error) {
    const auto fail = [error, &path](const QString& why) -> std::optional<PcmAudio> {
        if (error != nullptr) {
            *error = path + ": " + why;
        }
        return std::nullopt;
    };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("cannot be opened"));
    }
    const QByteArray bytes = file.readAll();
    if (bytes.size() < 12 || bytes.mid(0, 4) != "RIFF" || bytes.mid(8, 4) != "WAVE") {
        return fail(QStringLiteral("not a RIFF/WAVE file"));
    }
    int format = 0;
    int channels = 0;
    int rate = 0;
    int bits = 0;
    qsizetype dataStart = -1;
    qsizetype dataSize = 0;
    for (qsizetype pos = 12; pos + 8 <= bytes.size();) {
        const QByteArray id = bytes.mid(pos, 4);
        qsizetype size = static_cast<qsizetype>(le32(bytes.constData() + pos + 4));
        const qsizetype body = pos + 8;
        if (id == "fmt " && body + 16 <= bytes.size()) {
            format = le16(bytes.constData() + body);
            channels = le16(bytes.constData() + body + 2);
            rate = static_cast<int>(le32(bytes.constData() + body + 4));
            bits = le16(bytes.constData() + body + 14);
            if (format == 0xFFFE && size >= 26 && body + 26 <= bytes.size()) {
                format = le16(bytes.constData() + body + 24);  // WAVE_FORMAT_EXTENSIBLE: the sub format
            }
        } else if (id == "data") {
            dataStart = body;
            dataSize = std::min(size, bytes.size() - body);
            break;
        }
        pos = body + size + (size & 1);
    }
    if (dataStart < 0 || channels < 1 || rate <= 0) {
        return fail(QStringLiteral("no audio data"));
    }
    const bool integer = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool floating = format == 3 && bits == 32;
    if (!integer && !floating) {
        return fail(QStringLiteral("unsupported sample format"));
    }
    const int bytesPerSample = bits / 8;
    const qsizetype frames = dataSize / (static_cast<qsizetype>(bytesPerSample) * channels);
    PcmAudio audio;
    audio.sampleRate = rate;
    audio.samples.reserve(static_cast<std::size_t>(frames));
    const char* data = bytes.constData() + dataStart;
    for (qsizetype frame = 0; frame < frames; ++frame) {
        double sum = 0.0;
        for (int c = 0; c < channels; ++c) {
            const char* p = data + (frame * channels + c) * bytesPerSample;
            double value = 0.0;
            if (floating) {
                float f;
                std::memcpy(&f, p, 4);
                value = static_cast<double>(f) * 32768.0;
            } else if (bits == 8) {
                value = (static_cast<unsigned char>(p[0]) - 128) * 256.0;
            } else if (bits == 16) {
                value = static_cast<std::int16_t>(le16(p));
            } else if (bits == 24) {
                const std::int32_t v = (static_cast<unsigned char>(p[0]) << 8) | (static_cast<unsigned char>(p[1]) << 16) |
                                       (static_cast<std::int32_t>(static_cast<signed char>(p[2])) << 24);
                value = v / 65536.0;
            } else {
                value = static_cast<std::int32_t>(le32(p)) / 65536.0;
            }
            sum += value;
        }
        audio.samples.push_back(clip(sum / channels));
    }
    return audio;
}

PcmAudio resampled(const PcmAudio& audio, int rate) {
    if (audio.sampleRate == rate) {
        return audio;
    }
    Resampler resampler(audio.sampleRate, rate);
    PcmAudio result;
    result.sampleRate = rate;
    result.samples = resampler.process(audio.samples.data(), audio.samples.size());
    const auto tail = resampler.flush();
    result.samples.insert(result.samples.end(), tail.begin(), tail.end());
    return result;
}

}  // namespace vc::infra
