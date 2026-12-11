#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QString>

#include "application/ports/SpeechRecognizerPort.h"
#include "infrastructure/speech/VoskDecoder.h"

namespace vc::infra {

/**
 * One Vosk model per language listening to the same audio. Each model is asked for its own phrases (a grammar), and a
 * language without phrases has no recognizer running (no CPU). What the application hears is the result of the model
 * that matched a phrase of its grammar and not "[unk]"; if several did, the one with the higher confidence.
 *
 * The models end the utterance at slightly different moments, so a result is held for a short while (MERGE_WINDOW_S of
 * audio) until the others have reported, unless it is already a sure match of its grammar. The model that has not
 * reported by then is started again, so that its late result does not come as a second utterance.
 *
 * Works on the thread that calls it, like VoskDecoder: the recognizer worker runs it, the tests and `--listen-file` call
 * it directly. With one model it behaves as that VoskDecoder.
 */
class MultiDecoder {
public:
    /** How long, in seconds of audio, a result waits for the other models */
    static constexpr double MERGE_WINDOW_S = 0.4;
    /** The same when the result held is not a phrase of its grammar: the other model may still have the right one */
    static constexpr double MERGE_WINDOW_UNSURE_S = 1.5;
    /** A result of this confidence that is a phrase of its grammar is not held for the others */
    static constexpr double SURE_CONFIDENCE = 0.9;

    explicit MultiDecoder(std::shared_ptr<VoskApi> api);
    MultiDecoder(const MultiDecoder&) = delete;
    MultiDecoder& operator=(const MultiDecoder&) = delete;

    /** Loads the model folder of a language; false with the reason in `error` */
    bool addModel(const std::string& language, const QString& path, QString* error);
    [[nodiscard]] bool hasModel(const std::string& language) const;
    [[nodiscard]] std::vector<std::string> languages() const;

    /** The phrases of each language: the models of the other languages are put to rest */
    void setGrammars(const app::GrammarByLanguage& grammars);
    /** Free dictation with the model of `language` only (the grammar is kept for when it ends) */
    void setDictation(bool dictation, const std::string& language);
    /** The languages whose model is being fed audio now */
    [[nodiscard]] std::vector<std::string> activeLanguages() const;

    /** Feeds audio; returns what was said when the models have decided the utterance is over */
    std::optional<app::SpeechResult> accept(const std::int16_t* samples, std::size_t count);
    /** Ends the stream and returns what was being said, if anything */
    std::optional<app::SpeechResult> finish();
    /** Forgets the audio of the utterance in progress */
    void reset();

private:
    struct Slot {
        std::string language;
        std::unique_ptr<VoskDecoder> decoder;
        std::vector<std::string> grammar;
        bool active = false;
        /** Its result for the utterance being merged */
        std::optional<app::SpeechResult> pending;
    };

    void updateActivity();
    [[nodiscard]] bool isGrammarMatch(const Slot& slot, const app::SpeechResult& result) const;
    /** The best of the pending results (a phrase of the grammar, then the confidence), moved out; clears the others */
    std::optional<app::SpeechResult> takeBest();
    [[nodiscard]] double score(const Slot& slot, const app::SpeechResult& result) const;

    std::shared_ptr<VoskApi> api_;
    std::vector<Slot> slots_;
    app::GrammarByLanguage grammars_;
    bool dictation_ = false;
    std::string dictationLanguage_;
    /** Audio fed since the last reset, in samples; the time of the merge window */
    std::uint64_t fed_ = 0;
    std::optional<std::uint64_t> pendingSince_;
};

}  // namespace vc::infra
