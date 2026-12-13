#include "infrastructure/speech/VoskDecoder.h"

#include <algorithm>
#include <chrono>

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "application/voice/SpeechWords.h"

namespace vc::infra {

VoskDecoder::VoskDecoder(std::shared_ptr<VoskApi> api) : api_(std::move(api)) {}

VoskDecoder::~VoskDecoder() {
    if (recognizer_ != nullptr) {
        api_->recognizerFree(recognizer_);
    }
    if (model_ != nullptr) {
        api_->modelFree(model_);
    }
}

bool VoskDecoder::loadModel(const QString& path, QString* error) {
    if (model_ != nullptr) {
        return true;
    }
    model_ = api_->modelNew(path.toLocal8Bit().constData());
    if (model_ == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("the model in %1 could not be loaded").arg(path);
        }
        return false;
    }
    createRecognizer();
    return true;
}

std::string VoskDecoder::grammarJson() const {
    QJsonArray phrases;
    for (const auto& phrase : grammar_) {
        phrases.append(QString::fromStdString(phrase));
    }
    phrases.append(QStringLiteral("[unk]"));
    return QJsonDocument(phrases).toJson(QJsonDocument::Compact).toStdString();
}

void VoskDecoder::createRecognizer() {
    if (model_ == nullptr) {
        return;
    }
    if (recognizer_ != nullptr) {
        api_->recognizerFree(recognizer_);
    }
    recognizer_ = dictation_ ? api_->recognizerNew(model_, static_cast<float>(SAMPLE_RATE))
                             : api_->recognizerNewGrm(model_, static_cast<float>(SAMPLE_RATE), grammarJson().c_str());
    if (recognizer_ != nullptr) {
        api_->recognizerSetWords(recognizer_, 1);  // per-word confidence and end time
    } else {
        // nothing would be heard and nothing would say why
        qWarning().noquote() << "Speech recognition: the recognizer could not be created ("
                             << (dictation_ ? QStringLiteral("dictation") : QStringLiteral("grammar of %1 phrases").arg(grammar_.size()))
                             << ")";
    }
    fed_ = 0;
}

void VoskDecoder::setGrammar(const std::vector<std::string>& phrases) {
    if (phrases == grammar_ && recognizer_ != nullptr) {
        return;
    }
    grammar_ = phrases;
    if (dictation_) {
        return;  // used when the dictation ends
    }
    // always a new recognizer: vosk_recognizer_set_grm on a recognizer that is decoding (audio already fed, e.g. the
    // first officer heard through the speakers while the checklist moves to the next item) throws inside the library
    // and aborts the process. Creating one takes under 1 ms; the utterance in progress was for the old grammar anyway.
    createRecognizer();
}

void VoskDecoder::setDictation(bool dictation) {
    if (dictation == dictation_ && recognizer_ != nullptr) {
        return;
    }
    dictation_ = dictation;
    createRecognizer();  // a new one, as for the grammar: the mode of a running recognizer is not changed
}

std::optional<app::SpeechResult> VoskDecoder::accept(const std::int16_t* samples, std::size_t count) {
    if (recognizer_ == nullptr || count == 0) {
        return std::nullopt;
    }
    const auto begin = std::chrono::steady_clock::now();
    const int complete = api_->recognizerAcceptWaveform(recognizer_, samples, static_cast<int>(count));
    const auto decode = std::chrono::steady_clock::now() - begin;
    fed_ += count;
    lastDecodeMs_ = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(decode).count());
    if (complete != 1) {
        return std::nullopt;
    }
    auto result = parseResult(api_->recognizerResult(recognizer_), fedSeconds());
    if (result) {
        result->decodeMs = lastDecodeMs_;
    }
    return result;
}

std::optional<app::SpeechResult> VoskDecoder::finish() {
    if (recognizer_ == nullptr) {
        return std::nullopt;
    }
    const auto begin = std::chrono::steady_clock::now();
    auto result = parseResult(api_->recognizerFinalResult(recognizer_), fedSeconds());
    if (result) {
        result->decodeMs = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count());
    }
    return result;
}

void VoskDecoder::reset() {
    // vosk_recognizer_reset keeps the audio already received in the feature pipeline (the half of an utterance
    // comes back as a result later), so a fresh recognizer is made: the model is shared, it costs a few milliseconds
    createRecognizer();
}

std::optional<app::SpeechResult> VoskDecoder::parseResult(const char* json, double fedSeconds) {
    if (json == nullptr) {
        return std::nullopt;
    }
    const QJsonObject root = QJsonDocument::fromJson(QByteArray(json)).object();
    const QString text = root.value(QStringLiteral("text")).toString().trimmed();
    if (text.isEmpty()) {
        return std::nullopt;  // silence or noise: nothing was said
    }
    app::SpeechResult result;
    // "[unk] flight control check [unk]": the words outside the grammar at the ends are not part of what was said, and
    // their confidence does not count either
    const std::string heard = text.toStdString();
    result.text = app::withoutEdgeUnknown(heard);
    result.unknownWords = result.text.find("[unk]") != std::string::npos;
    const bool stripped = result.text != heard;

    const QJsonArray array = root.value(QStringLiteral("result")).toArray();
    int skipFirst = 0;
    int skipLast = 0;
    if (stripped) {
        const auto isUnknown = [&array](int i) {
            return array.at(i).toObject().value(QStringLiteral("word")).toString() == QStringLiteral("[unk]");
        };
        while (skipFirst < array.size() && isUnknown(skipFirst)) {
            ++skipFirst;
        }
        while (skipLast < array.size() - skipFirst && isUnknown(array.size() - 1 - skipLast)) {
            ++skipLast;
        }
    }
    double sum = 0.0;
    int words = 0;
    double lastEnd = -1.0;
    for (int i = 0; i < array.size(); ++i) {
        const QJsonObject word = array.at(i).toObject();
        lastEnd = std::max(lastEnd, word.value(QStringLiteral("end")).toDouble(-1.0));
        if (i < skipFirst || i >= array.size() - skipLast) {
            continue;
        }
        sum += word.value(QStringLiteral("conf")).toDouble(1.0);
        ++words;
    }
    result.confidence = words > 0 ? sum / words : 0.0;
    if (lastEnd >= 0.0) {
        result.endpointDelayMs = std::max(0, static_cast<int>((fedSeconds - lastEnd) * 1000.0 + 0.5));
    }
    return result;
}

}  // namespace vc::infra
