#include "infrastructure/speech/MultiDecoder.h"

#include <algorithm>

namespace vc::infra {

MultiDecoder::MultiDecoder(std::shared_ptr<VoskApi> api) : api_(std::move(api)) {}

bool MultiDecoder::addModel(const std::string& language, const QString& path, QString* error) {
    if (hasModel(language)) {
        return true;
    }
    auto decoder = std::make_unique<VoskDecoder>(api_);
    if (!decoder->loadModel(path, error)) {
        return false;
    }
    Slot slot;
    slot.language = language;
    slot.decoder = std::move(decoder);
    slots_.push_back(std::move(slot));
    updateActivity();
    return true;
}

bool MultiDecoder::hasModel(const std::string& language) const {
    return std::any_of(slots_.begin(), slots_.end(), [&](const Slot& s) { return s.language == language; });
}

std::vector<std::string> MultiDecoder::languages() const {
    std::vector<std::string> result;
    for (const auto& slot : slots_) {
        result.push_back(slot.language);
    }
    return result;
}

std::vector<std::string> MultiDecoder::activeLanguages() const {
    std::vector<std::string> result;
    for (const auto& slot : slots_) {
        if (slot.active) {
            result.push_back(slot.language);
        }
    }
    return result;
}

void MultiDecoder::setGrammars(const app::GrammarByLanguage& grammars) {
    grammars_ = grammars;
    updateActivity();
}

void MultiDecoder::setDictation(bool dictation, const std::string& language) {
    dictation_ = dictation;
    dictationLanguage_ = language;
    updateActivity();
}

void MultiDecoder::updateActivity() {
    for (auto& slot : slots_) {
        const auto grammar = grammars_.find(slot.language);
        const bool wanted = dictation_ ? slot.language == dictationLanguage_
                                       : grammar != grammars_.end() && !grammar->second.empty();
        slot.grammar = grammar != grammars_.end() ? grammar->second : std::vector<std::string>{};
        // the dictation mode is set first: in dictation the decoder only keeps the grammar
        slot.decoder->setDictation(dictation_ && wanted);
        if (wanted && !dictation_) {
            slot.decoder->setGrammar(slot.grammar);
        }
        if (wanted && !slot.active) {
            slot.decoder->reset();  // it was resting: what it had in its pipeline is old
        }
        slot.active = wanted;
        if (!wanted) {
            slot.pending.reset();
        }
    }
    if (std::none_of(slots_.begin(), slots_.end(), [](const Slot& s) { return s.pending.has_value(); })) {
        pendingSince_.reset();
    }
}

bool MultiDecoder::isGrammarMatch(const Slot& slot, const app::SpeechResult& result) const {
    return !dictation_ && !result.unknownWords &&
           std::find(slot.grammar.begin(), slot.grammar.end(), result.text) != slot.grammar.end();
}

double MultiDecoder::score(const Slot& slot, const app::SpeechResult& result) const {
    // a phrase of the grammar beats words of it strung together, which beats words outside it
    const double rank = isGrammarMatch(slot, result) ? 2.0 : (!result.unknownWords ? 1.0 : 0.0);
    return rank * 10.0 + result.confidence;
}

std::optional<app::SpeechResult> MultiDecoder::takeBest() {
    Slot* best = nullptr;
    for (auto& slot : slots_) {
        if (slot.pending && (best == nullptr || score(slot, *slot.pending) > score(*best, *best->pending))) {
            best = &slot;
        }
    }
    if (best == nullptr) {
        return std::nullopt;
    }
    auto result = std::move(*best->pending);
    for (auto& slot : slots_) {
        const bool silent = slot.active && !slot.pending;
        slot.pending.reset();
        if (silent) {
            slot.decoder->reset();  // still on the same utterance: its result would come later as a second one
        }
    }
    pendingSince_.reset();
    return result;
}

std::optional<app::SpeechResult> MultiDecoder::accept(const std::int16_t* samples, std::size_t count) {
    fed_ += count;
    for (auto& slot : slots_) {
        if (!slot.active) {
            continue;
        }
        if (auto result = slot.decoder->accept(samples, count)) {
            result->language = slot.language;
            if (!slot.pending || score(slot, *result) > score(slot, *slot.pending)) {
                slot.pending = std::move(result);
            }
            if (!pendingSince_) {
                pendingSince_ = fed_;
            }
        }
    }
    if (!pendingSince_) {
        return std::nullopt;
    }
    const bool everyone = std::all_of(slots_.begin(), slots_.end(), [](const Slot& s) { return !s.active || s.pending; });
    bool sure = false;
    bool match = false;
    for (const auto& slot : slots_) {
        const bool isMatch = slot.pending && isGrammarMatch(slot, *slot.pending);
        match = match || isMatch;
        sure = sure || (isMatch && slot.pending->confidence >= SURE_CONFIDENCE);
    }
    // a result that is not a phrase of its grammar ("altitude [unk]" of the English model for a Spanish "altitud cinco
    // mil") is not worth more than the one of the model that has not closed the utterance yet: it waits longer for it
    const double window = match ? MERGE_WINDOW_S : MERGE_WINDOW_UNSURE_S;
    const bool expired = static_cast<double>(fed_ - *pendingSince_) / VoskDecoder::SAMPLE_RATE >= window;
    if (everyone || expired || sure) {
        return takeBest();
    }
    return std::nullopt;
}

std::optional<app::SpeechResult> MultiDecoder::finish() {
    for (auto& slot : slots_) {
        if (!slot.active) {
            continue;
        }
        if (auto result = slot.decoder->finish()) {
            result->language = slot.language;
            if (!slot.pending || score(slot, *result) > score(slot, *slot.pending)) {
                slot.pending = std::move(result);
            }
        }
    }
    return takeBest();
}

void MultiDecoder::reset() {
    for (auto& slot : slots_) {
        slot.pending.reset();
        if (slot.active) {
            slot.decoder->reset();
        }
    }
    pendingSince_.reset();
    fed_ = 0;
}

}  // namespace vc::infra
