#include "infrastructure/speech/RecognizerWorker.h"

#include <QAudioSource>
#include <QDebug>
#include <QIODevice>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace vc::infra {

RecognizerWorker::RecognizerWorker(std::shared_ptr<VoskApi> api, std::shared_ptr<RecognizerShared> shared)
    : api_(std::move(api)), shared_(std::move(shared)) {
    watchdog_ = new QTimer(this);
    watchdog_->setInterval(WATCHDOG_MS);
    connect(watchdog_, &QTimer::timeout, this, &RecognizerWorker::watchAudio);
}

RecognizerWorker::~RecognizerWorker() {
    stop();
}

void RecognizerWorker::fail(const QString& message) {
    qWarning().noquote() << "Speech recognition:" << message;
    std::lock_guard lock(shared_->mutex);
    shared_->error = message.toStdString();
}

bool RecognizerWorker::loadModels(const QMap<QString, QString>& models, const QString& voiceLanguage) {
    if (!decoder_ || models != models_) {
        decoder_ = std::make_unique<MultiDecoder>(api_);
        for (auto it = models.begin(); it != models.end(); ++it) {
            QString error;
            if (!decoder_->addModel(it.key().toStdString(), it.value(), &error)) {
                decoder_.reset();
                fail(error);
                return false;
            }
            qInfo().noquote() << "Speech recognition: model" << it.key() << "loaded from" << it.value();
        }
        models_ = models;
    }
    voiceLanguage_ = voiceLanguage;
    modeChanged();
    return true;
}

void RecognizerWorker::start(const QAudioDevice& device, const QMap<QString, QString>& models,
                             const QString& voiceLanguage) {
    stop();
    if (!loadModels(models, voiceLanguage)) {
        return;
    }
    if (device.isNull()) {
        fail(QStringLiteral("no audio input device"));
        return;
    }
    QAudioFormat wanted;
    wanted.setSampleRate(VoskDecoder::SAMPLE_RATE);
    wanted.setChannelCount(1);
    wanted.setSampleFormat(QAudioFormat::Int16);
    format_ = device.isFormatSupported(wanted) ? wanted : device.preferredFormat();
    if (format_.sampleFormat() == QAudioFormat::Unknown) {
        fail(QStringLiteral("the device %1 offers no usable audio format").arg(device.description()));
        return;
    }
    resampler_ = format_.sampleRate() != VoskDecoder::SAMPLE_RATE
                     ? std::make_unique<Resampler>(format_.sampleRate(), VoskDecoder::SAMPLE_RATE)
                     : nullptr;

    source_ = std::make_unique<QAudioSource>(device, format_);
    io_ = source_->start();
    if (io_ == nullptr || source_->error() != QAudio::NoError) {
        fail(QStringLiteral("the microphone %1 could not be opened (error %2); is microphone access allowed in the "
                            "Windows privacy settings?")
                 .arg(device.description())
                 .arg(static_cast<int>(source_->error())));
        source_.reset();
        io_ = nullptr;
        return;
    }
    {
        std::lock_guard lock(shared_->mutex);
        shared_->error.clear();
    }
    wasSuspended_ = shared_->suspended.load();
    readyRead_ = connect(io_, &QIODevice::readyRead, this, &RecognizerWorker::onReadyRead);
    beginStats();
    qInfo().noquote() << "Speech recognition: listening on" << device.description() << "at" << format_.sampleRate()
                      << "Hz," << format_.channelCount() << "channel(s)";
}

void RecognizerWorker::startFromSource(QIODevice* source, const QAudioFormat& format,
                                       const QMap<QString, QString>& models, const QString& voiceLanguage) {
    stop();
    if (!loadModels(models, voiceLanguage)) {
        return;
    }
    {
        // stopped (and the source perhaps destroyed) before this call came: the source is not touched
        std::lock_guard lock(shared_->sourceMutex);
        if (shared_->source != source) {
            return;
        }
        io_ = source;
        readyRead_ = connect(io_, &QIODevice::readyRead, this, &RecognizerWorker::onReadyRead);
    }
    format_ = format;
    resampler_ = format_.sampleRate() != VoskDecoder::SAMPLE_RATE
                     ? std::make_unique<Resampler>(format_.sampleRate(), VoskDecoder::SAMPLE_RATE)
                     : nullptr;
    wasSuspended_ = shared_->suspended.load();
    beginStats();
    qInfo().noquote() << "Speech recognition: listening on an audio source at" << format_.sampleRate() << "Hz";
    // audio the source received while the models were loading: its readyRead came before the connection, read it now
    // (otherwise it waits for the next readyRead, which may never come)
    QMetaObject::invokeMethod(this, &RecognizerWorker::onReadyRead, Qt::QueuedConnection);
}

void RecognizerWorker::stop() {
    if (source_ || io_ != nullptr) {
        if (source_) {
            source_->stop();
            source_.reset();
        } else {
            disconnect(readyRead_);  // a source of the caller (tests): not ours to close, perhaps destroyed already
        }
        readyRead_ = {};
        io_ = nullptr;
        if (decoder_) {
            decoder_->reset();
        }
        qInfo().noquote() << "Speech recognition: microphone closed," << statsSummary();
        setMicrophoneProblem(app::MicrophoneProblem::None);
        watchdog_->stop();
    }
    resampler_.reset();
}

void RecognizerWorker::modeChanged() {
    if (!decoder_) {
        return;
    }
    app::GrammarByLanguage grammars;
    {
        std::lock_guard lock(shared_->mutex);
        grammars = shared_->grammars;
    }
    decoder_->setDictation(shared_->dictation.load(), voiceLanguage_.toStdString());  // first: the grammar is kept
    decoder_->setGrammars(grammars);
}

void RecognizerWorker::suspendedChanged() {
    // the audio of a soft mute is dropped in onReadyRead; what was being said before it is forgotten here
    if (shared_->suspended.load() && decoder_) {
        decoder_->reset();
    }
}

void RecognizerWorker::onReadyRead() {
    if (io_ == nullptr) {
        return;
    }
    QByteArray bytes;
    if (source_) {
        bytes = io_->readAll();  // our microphone
    } else {
        // the source of the caller: only while the session has not stopped listening to it (it may be gone then)
        std::lock_guard lock(shared_->sourceMutex);
        if (shared_->source != io_) {
            return;
        }
        bytes = io_->readAll();
    }
    const int channels = format_.channelCount();
    std::vector<std::int16_t> mono;
    const auto bytesPerSample = static_cast<qsizetype>(format_.bytesPerSample());
    const qsizetype frames = bytesPerSample > 0 ? bytes.size() / (bytesPerSample * channels) : 0;
    mono.reserve(static_cast<std::size_t>(frames));
    const char* data = bytes.constData();
    for (qsizetype frame = 0; frame < frames; ++frame) {
        double sum = 0.0;
        for (int c = 0; c < channels; ++c) {
            const char* p = data + (frame * channels + c) * bytesPerSample;
            switch (format_.sampleFormat()) {
                case QAudioFormat::Int16: sum += *reinterpret_cast<const std::int16_t*>(p); break;
                case QAudioFormat::Float: sum += static_cast<double>(*reinterpret_cast<const float*>(p)) * 32767.0; break;
                case QAudioFormat::Int32: sum += *reinterpret_cast<const std::int32_t*>(p) / 65536.0; break;
                case QAudioFormat::UInt8: sum += (*reinterpret_cast<const std::uint8_t*>(p) - 128) * 256.0; break;
                default: break;
            }
        }
        const double mixed = sum / channels;
        mono.push_back(static_cast<std::int16_t>(mixed > 32767.0 ? 32767 : (mixed < -32768.0 ? -32768 : mixed)));
    }
    if (resampler_) {
        mono = resampler_->process(mono.data(), mono.size());
    }
    feed(mono.data(), mono.size());
}

void RecognizerWorker::setMicrophoneProblem(app::MicrophoneProblem problem) {
    shared_->microphoneProblem = static_cast<int>(problem);
}

void RecognizerWorker::beginStats() {
    setMicrophoneProblem(app::MicrophoneProblem::None);
    stats_ = AudioStats{};
    watchdog_->start();
}

QString RecognizerWorker::statsSummary() const {
    return QStringLiteral("heard %1 s of audio (%2 s of it not listened to: soft mute or the crew speaking), peak %3, "
                          "%4 result(s)")
        .arg(stats_.seconds, 0, 'f', 0)
        .arg(stats_.suspendedSeconds, 0, 'f', 0)
        .arg(stats_.peak)
        .arg(stats_.results);
}

void RecognizerWorker::watchAudio() {
    if (io_ == nullptr) {
        return;
    }
    if (stats_.chunks == stats_.chunksAtLastWatch) {
        setMicrophoneProblem(app::MicrophoneProblem::NoAudio);
        if (!stats_.silentWarned) {
            stats_.silentWarned = true;
            qWarning().noquote() << "Speech recognition: no audio from the microphone for" << WATCHDOG_MS / 1000
                                 << "s (muted in Windows, or another program uses it exclusively?)";
        }
    } else {
        stats_.silentWarned = false;
    }
    stats_.chunksAtLastWatch = stats_.chunks;
    if (stats_.seconds >= SILENT_AFTER_S && stats_.peak < MIN_PEAK && !stats_.quietWarned) {
        stats_.quietWarned = true;
        qWarning().noquote() << "Speech recognition: the microphone delivers (almost) only silence, peak" << stats_.peak
                             << "(muted in Windows, wrong device, or its level is at zero?)";
    }
    if (stats_.suspendedRunSeconds >= LONG_SUSPENSION_S && !stats_.suspensionWarned) {
        stats_.suspensionWarned = true;
        qWarning().noquote() << "Speech recognition: the captain has not been listened to for" << LONG_SUSPENSION_S
                             << "s (soft mute held, or the crew keeps speaking)";
    }
}

void RecognizerWorker::feed(const std::int16_t* samples, std::size_t count) {
    if (!decoder_ || count == 0) {
        return;
    }
    // the level of the audio in windows of 20 ms: the speech energy is counted by what is loud, not by the chunk
    constexpr std::size_t WINDOW = VoskDecoder::SAMPLE_RATE / 50;
    int peak = 0;
    double loudSeconds = 0.0;
    for (std::size_t at = 0; at < count; at += WINDOW) {
        const std::size_t n = std::min(WINDOW, count - at);
        double sumSquares = 0.0;
        for (std::size_t i = at; i < at + n; ++i) {
            const int v = std::abs(static_cast<int>(samples[i]));
            peak = std::max(peak, v);
            sumSquares += static_cast<double>(v) * v;
        }
        if (std::sqrt(sumSquares / static_cast<double>(n)) >= SPEECH_RMS) {
            loudSeconds += static_cast<double>(n) / VoskDecoder::SAMPLE_RATE;
        }
    }
    const double seconds = static_cast<double>(count) / VoskDecoder::SAMPLE_RATE;
    ++stats_.chunks;
    stats_.seconds += seconds;
    stats_.peak = std::max(stats_.peak, peak);
    // what the user is told: real audio clears the problem at once; only silence for a while is a problem
    if (peak >= MIN_PEAK ||
        shared_->microphoneProblem.load() == static_cast<int>(app::MicrophoneProblem::NoAudio)) {
        setMicrophoneProblem(app::MicrophoneProblem::None);  // (NoAudio: audio arrives again, its level is judged below)
    }
    if (stats_.seconds >= SILENT_AFTER_S && stats_.peak < MIN_PEAK) {
        setMicrophoneProblem(app::MicrophoneProblem::Silent);
    }

    const bool suspended = shared_->suspended.load();
    if (suspended) {
        if (!wasSuspended_) {
            decoder_->reset();
        }
        wasSuspended_ = true;
        stats_.suspendedSeconds += seconds;
        stats_.suspendedRunSeconds += seconds;
        return;  // soft mute: nothing is heard
    }
    wasSuspended_ = false;
    stats_.suspendedRunSeconds = 0.0;
    stats_.suspensionWarned = false;
    if (loudSeconds > 0.0) {
        stats_.loudSinceResult += loudSeconds;
        if (stats_.loudSinceResult >= stats_.nextWarnAt) {
            QStringList grammars;
            for (const auto& language : decoder_->activeLanguages()) {
                grammars << QString::fromStdString(language);
            }
            qWarning().noquote() << "Speech recognition: no result after" << static_cast<int>(stats_.loudSinceResult)
                                 << "s of audio with speech energy (peak" << stats_.peak << ", models listening:"
                                 << (grammars.isEmpty() ? QStringLiteral("none") : grammars.join(QLatin1Char('+')))
                                 << ")";
            stats_.nextWarnAt = std::min(stats_.nextWarnAt * 2.0, 240.0);
        }
    }
    if (auto result = decoder_->accept(samples, count)) {
        qInfo().noquote() << "Speech recognition:" << QString::fromStdString(result->text) << result->confidence
                          << QStringLiteral("[%1]").arg(QString::fromStdString(result->language));
        ++stats_.results;
        stats_.loudSinceResult = 0.0;
        stats_.nextWarnAt = LOUD_WITHOUT_RESULT_S;
        std::lock_guard lock(shared_->mutex);
        shared_->results.push_back(std::move(*result));
    }
}

}  // namespace vc::infra
