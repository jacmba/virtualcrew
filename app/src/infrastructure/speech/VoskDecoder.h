#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QString>

#include "application/ports/SpeechRecognizerPort.h"
#include "infrastructure/speech/VoskApi.h"

namespace vc::infra {

/**
 * The Vosk engine on a stream of 16 kHz mono 16 bit audio: one model, one recognizer restricted to a grammar. Works
 * on the thread that calls it (no Qt event loop needed): the recognizer adapter runs it on its worker thread, the
 * tests and `--listen-file` call it directly.
 */
class VoskDecoder {
public:
    static constexpr int SAMPLE_RATE = 16000;

    explicit VoskDecoder(std::shared_ptr<VoskApi> api);
    ~VoskDecoder();
    VoskDecoder(const VoskDecoder&) = delete;
    VoskDecoder& operator=(const VoskDecoder&) = delete;

    /** Loads the model folder (am, conf, graph, ivector); false with the reason in `error` */
    bool loadModel(const QString& path, QString* error);
    [[nodiscard]] bool hasModel() const { return model_ != nullptr; }

    /** The phrases to listen for (lowercase words); "[unk]" is added so that other words do not become a phrase */
    void setGrammar(const std::vector<std::string>& phrases);

    /**
     * Free dictation: no grammar, the engine reports whatever it understands (the grammar is kept for when the
     * dictation ends). A new recognizer is made when the mode changes.
     */
    void setDictation(bool dictation);
    [[nodiscard]] bool dictation() const { return dictation_; }

    /** Feeds audio; returns what was said when the engine decides the utterance is over (silence after speech) */
    std::optional<app::SpeechResult> accept(const std::int16_t* samples, std::size_t count);
    /** Ends the stream and returns what was being said, if anything */
    std::optional<app::SpeechResult> finish();
    /** Forgets the audio of the utterance in progress (and starts the time of the stream again) */
    void reset();

    /** Seconds of audio fed since the start or the last reset: the time base of the words of a result */
    [[nodiscard]] double fedSeconds() const { return static_cast<double>(fed_) / SAMPLE_RATE; }

    /** Parses a result of the engine (JSON with "text" and, with words, "result": [{"conf", "end", "word"}]) */
    [[nodiscard]] static std::optional<app::SpeechResult> parseResult(const char* json, double fedSeconds);

private:
    void createRecognizer();
    [[nodiscard]] std::string grammarJson() const;

    std::shared_ptr<VoskApi> api_;
    VoskApi::Model* model_ = nullptr;
    VoskApi::Recognizer* recognizer_ = nullptr;
    std::vector<std::string> grammar_;
    bool dictation_ = false;
    std::uint64_t fed_ = 0;
    int lastDecodeMs_ = 0;
};

}  // namespace vc::infra
