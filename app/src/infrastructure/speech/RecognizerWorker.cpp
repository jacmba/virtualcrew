#include "infrastructure/speech/RecognizerWorker.h"

#include <QAudioSource>
#include <QDebug>
#include <QIODevice>

namespace vc::infra {

RecognizerWorker::RecognizerWorker(std::shared_ptr<VoskApi> api, std::shared_ptr<RecognizerShared> shared)
    : api_(std::move(api)), shared_(std::move(shared)) {}

RecognizerWorker::~RecognizerWorker() {
    stop();
}

void RecognizerWorker::fail(const QString& message) {
    qWarning().noquote() << "Speech recognition:" << message;
    std::lock_guard lock(shared_->mutex);
    shared_->error = message.toStdString();
}

void RecognizerWorker::start(const QAudioDevice& device, const QMap<QString, QString>& models,
                             const QString& voiceLanguage) {
    stop();
    if (!decoder_ || models != models_) {
        decoder_ = std::make_unique<MultiDecoder>(api_);
        for (auto it = models.begin(); it != models.end(); ++it) {
            QString error;
            if (!decoder_->addModel(it.key().toStdString(), it.value(), &error)) {
                decoder_.reset();
                fail(error);
                return;
            }
            qInfo().noquote() << "Speech recognition: model" << it.key() << "loaded from" << it.value();
        }
        models_ = models;
    }
    voiceLanguage_ = voiceLanguage;
    modeChanged();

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
    connect(io_, &QIODevice::readyRead, this, &RecognizerWorker::onReadyRead);
    qInfo().noquote() << "Speech recognition: listening on" << device.description() << "at" << format_.sampleRate()
                      << "Hz," << format_.channelCount() << "channel(s)";
}

void RecognizerWorker::stop() {
    if (source_) {
        source_->stop();
        source_.reset();
        io_ = nullptr;
        if (decoder_) {
            decoder_->reset();
        }
        qInfo() << "Speech recognition: microphone closed";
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
    const QByteArray bytes = io_->readAll();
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

void RecognizerWorker::feed(const std::int16_t* samples, std::size_t count) {
    if (!decoder_ || count == 0) {
        return;
    }
    const bool suspended = shared_->suspended.load();
    if (suspended) {
        if (!wasSuspended_) {
            decoder_->reset();
        }
        wasSuspended_ = true;
        return;  // soft mute: nothing is heard
    }
    wasSuspended_ = false;
    if (auto result = decoder_->accept(samples, count)) {
        qInfo().noquote() << "Speech recognition:" << QString::fromStdString(result->text) << result->confidence;
        std::lock_guard lock(shared_->mutex);
        shared_->results.push_back(std::move(*result));
    }
}

}  // namespace vc::infra
