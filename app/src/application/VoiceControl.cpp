#include "application/VoiceControl.h"

#include <algorithm>
#include <cstdio>
#include <unordered_set>

#include "application/voice/SpeechText.h"
#include "application/voice/VoiceTestGrammar.h"

namespace vc::app {

std::string VoiceHeard::describe() const {
    const char* verdict = "";
    switch (outcome) {
        case Outcome::Muted: verdict = "ignored, muted"; break;
        case Outcome::CrewSpeaking: verdict = "ignored, the crew was speaking"; break;
        case Outcome::Unknown: verdict = "rejected, not a phrase of the grammar"; break;
        case Outcome::LowConfidence: verdict = "rejected, low confidence"; break;
        case Outcome::NoAction: verdict = "accepted, no action now"; break;
        case Outcome::Primary: verdict = "accepted, primary action"; break;
        case Outcome::BriefingStart: verdict = "accepted, briefing requested"; break;
        case Outcome::Dictation: verdict = "dictation"; break;
        case Outcome::Order: verdict = "accepted, autopilot order"; break;
        case Outcome::Command: verdict = "accepted, command"; break;
    }
    char confidenceText[16];
    std::snprintf(confidenceText, sizeof confidenceText, "%.2f", confidence);
    return "\"" + text + "\" (" + confidenceText + "), " + verdict + " [" + std::to_string(endpointDelayMs) +
           " ms end of speech to result, " + std::to_string(decodeMs) + " ms decoding]";
}

VoiceControl::~VoiceControl() {
    if (recognizer_ != nullptr && recognizer_->running()) {
        recognizer_->stop();
    }
    if (softMute_ != nullptr) {
        softMute_->setHandler({});
    }
}

void VoiceControl::attach(SpeechRecognizerPort* recognizer, HoldObserverPort* softMute, DiagnosticLog* log) {
    recognizer_ = recognizer;
    softMute_ = softMute;
    log_ = log;
    if (recognizer_ != nullptr && !language_.empty()) {
        recognizer_->setLanguage(language_);
    }
    if (softMute_ != nullptr) {
        softMute_->setHandler([this](bool held) { onSoftMute(held); });
    }
    apply();
}

void VoiceControl::info(const std::string& message) const {
    if (log_ != nullptr) {
        log_->info(message);
    }
}

void VoiceControl::configure(const Settings& settings) {
    const bool requested = settings.operationMode == OperationMode::VoiceRecognition;
    const bool enabled = requested && voiceRecognitionAvailable(settings.voiceLanguage);
    if (requested && !enabled) {
        if (!warnedLanguage_) {  // once, not at every change of the settings
            warnedLanguage_ = true;
            info("Voice recognition is not available for the voice language '" + settings.voiceLanguage +
                 "': working as Button mode");
        }
    } else {
        warnedLanguage_ = false;
    }
    const bool restart = enabled && (settings.audioInputDevice != device_ || settings.voiceLanguage != language_);
    if (!enabled) {
        status_.hardMuted = true;  // the next time the mode is switched on, the app does not listen until asked to
        status_.softMuted = false;
        primary_.clear();
        shown_.clear();
        grammar_.clear();
        briefing_.clear();
        commands_.clear();
        global_.clear();
        orders_.clear();
        ordersKey_.clear();
        status_.say.clear();
        setDictation(false);
    }
    status_.enabled = enabled;
    device_ = settings.audioInputDevice;
    if (recognizer_ != nullptr && settings.voiceLanguage != language_) {
        recognizer_->setLanguage(settings.voiceLanguage);
    }
    language_ = settings.voiceLanguage;
    softMuteBinding_ = settings.softMuteButton;
    if (softMute_ != nullptr) {
        softMute_->bind(enabled ? softMuteBinding_ : ButtonBinding{});
    }
    if (restart && recognizer_ != nullptr && recognizer_->running()) {
        recognizer_->stop();  // apply() opens it again on the new device
    }
    apply();
}

void VoiceControl::toggleHardMute() {
    status_.hardMuted = !status_.hardMuted;
    info(status_.hardMuted ? "Voice: microphone muted (primary button)" : "Voice: microphone on (primary button)");
    apply();
}

void VoiceControl::onSoftMute(bool held) {
    status_.softMuted = held;
    applySuspension();
    info(held ? "Voice: soft mute on" : "Voice: soft mute off");
}

void VoiceControl::setCrewSpeaking(bool speaking) {
    if (speaking == crewSpeaking_) {
        return;
    }
    crewSpeaking_ = speaking;
    applySuspension();
}

void VoiceControl::applySuspension() {
    if (recognizer_ != nullptr) {
        recognizer_->setSuspended(status_.softMuted || crewSpeaking_);
    }
}

void VoiceControl::apply() {
    status_.available = recognizer_ != nullptr && recognizer_->available();
    status_.unavailableReason = recognizer_ == nullptr ? "no speech recognizer in this build"
                                : status_.available   ? std::string()
                                                      : recognizer_->unavailableReason();
    if (recognizer_ == nullptr) {
        return;
    }
    const bool wanted = status_.enabled && status_.available && !status_.hardMuted;
    if (wanted && !recognizer_->running()) {
        rebuildGrammar();
        recognizer_->setSuspended(status_.softMuted || crewSpeaking_);
        recognizer_->setDictation(dictation_);
        recognizer_->start(device_);
        info("Voice: listening on " + (device_.empty() ? std::string("the default input device") : device_));
    } else if (!wanted && recognizer_->running()) {
        recognizer_->stop();
        info("Voice: microphone closed");
    }
    if (!status_.listening()) {
        status_.microphoneProblem = MicrophoneProblem::None;
    }
}

VoiceControl::Entry VoiceControl::makeEntry(const RecognizedPhrase& phrase) const {
    Entry entry;
    entry.text = normalizeSpeech(phrase.text);
    entry.language = phrase.language.empty() ? defaultLanguage() : phrase.language;
    entry.spelled = recognitionSpelling(entry.language, entry.text);
    return entry;
}

void VoiceControl::setPrimaryPhrases(const std::vector<std::string>& say, const std::vector<std::string>& alsoAccepted) {
    const auto tagged = [](const std::vector<std::string>& phrases) {
        std::vector<RecognizedPhrase> result;
        for (const auto& phrase : phrases) {
            result.emplace_back(phrase);
        }
        return result;
    };
    setPrimaryPhrases(tagged(say), tagged(alsoAccepted));
}

void VoiceControl::setPrimaryPhrases(const std::vector<RecognizedPhrase>& say, const std::vector<RecognizedPhrase>& alsoAccepted) {
    std::vector<std::string> shown;
    std::vector<Entry> entries;
    const auto add = [&](const std::vector<RecognizedPhrase>& phrases, bool show) {
        for (const auto& phrase : phrases) {
            auto entry = makeEntry(phrase);
            if (entry.text.empty()) {
                continue;
            }
            if (show && std::find(shown.begin(), shown.end(), entry.text) == shown.end()) {
                shown.push_back(entry.text);  // shown even when no model can hear it
            }
            if (phrase.recognized && std::find(entries.begin(), entries.end(), entry) == entries.end()) {
                entries.push_back(std::move(entry));
            }
        }
    };
    add(say, true);
    add(alsoAccepted, false);
    if (entries == primary_ && shown == shown_) {
        return;
    }
    primary_ = std::move(entries);
    shown_ = shown;
    status_.say = std::move(shown);
    rebuildGrammar();
}

void VoiceControl::setBriefingPhrases(const std::vector<RecognizedPhrase>& phrases) {
    std::vector<Entry> entries;
    for (const auto& phrase : phrases) {
        auto entry = makeEntry(phrase);
        if (!entry.text.empty() && phrase.recognized && std::find(entries.begin(), entries.end(), entry) == entries.end()) {
            entries.push_back(std::move(entry));
        }
    }
    if (entries == briefing_) {
        return;
    }
    briefing_ = std::move(entries);
    rebuildGrammar();
}

void VoiceControl::setCommandPhrases(const std::vector<RecognizedPhrase>& phrases) {
    std::vector<Entry> entries;
    for (const auto& phrase : phrases) {
        auto entry = makeEntry(phrase);
        if (!entry.text.empty() && phrase.recognized && std::find(entries.begin(), entries.end(), entry) == entries.end()) {
            entries.push_back(std::move(entry));
        }
    }
    if (entries == commands_) {
        return;
    }
    commands_ = std::move(entries);
    rebuildGrammar();
}

void VoiceControl::setOrderPhrases(const std::vector<RecognizedPhrase>& phrases, const std::string& key) {
    if (!key.empty() && key == ordersKey_) {
        return;
    }
    ordersKey_ = key;
    std::map<std::string, std::unordered_map<std::string, std::string>> orders;
    for (const auto& phrase : phrases) {
        const auto entry = makeEntry(phrase);
        if (!entry.text.empty() && phrase.recognized) {
            orders[entry.language].emplace(entry.spelled, entry.text);
        }
    }
    if (orders == orders_) {
        return;
    }
    orders_ = std::move(orders);
    rebuildGrammar();
}

void VoiceControl::setDictation(bool dictation) {
    if (dictation == dictation_) {
        return;
    }
    dictation_ = dictation;
    if (recognizer_ != nullptr) {
        recognizer_->setDictation(dictation);
    }
}

void VoiceControl::rebuildGrammar() {
    // the words the captain always can say: in the voice language, and the English ones when the English model listens
    // anyway (the checklists of the Spanish voice)
    global_.clear();
    const auto addGlobal = [this](const std::string& language) {
        for (const auto& phrase : globalVoicePhrases(language)) {
            global_.push_back({phrase, recognitionSpelling(language, phrase), language});
        }
    };
    addGlobal(defaultLanguage());
    const auto listensTo = [this](const std::string& language) {
        const auto has = [&language](const std::vector<Entry>& entries) {
            return std::any_of(entries.begin(), entries.end(), [&](const Entry& e) { return e.language == language; });
        };
        return has(primary_) || has(briefing_) || has(commands_);
    };
    if (defaultLanguage() != "en" && listensTo("en")) {
        addGlobal("en");
    }

    GrammarByLanguage grammar;
    std::map<std::string, std::unordered_set<std::string>> seen;  // the order lists are long: no linear search
    const auto add = [&](const std::string& language, const std::string& spelled) {
        if (seen[language].insert(spelled).second) {
            grammar[language].push_back(spelled);
        }
    };
    for (const auto* entries : {&primary_, &briefing_, &commands_, &global_}) {
        for (const auto& entry : *entries) {
            add(entry.language, entry.spelled);
        }
    }
    for (const auto& [language, phrases] : orders_) {
        for (const auto& [spelled, text] : phrases) {
            (void)text;
            add(language, spelled);
        }
    }
    if (grammar == grammar_) {
        return;
    }
    grammar_ = std::move(grammar);
    if (recognizer_ != nullptr) {
        recognizer_->setGrammars(grammar_);
    }
}

namespace {

/** The heard words are some of the words of the phrase, in its order: at least two and half of them */
bool isPartOf(const std::vector<std::string>& heard, const std::vector<std::string>& phrase) {
    if (heard.size() < 2 || heard.size() * 2 < phrase.size() || heard.size() >= phrase.size()) {
        return false;
    }
    std::size_t next = 0;
    for (const auto& word : phrase) {
        if (next < heard.size() && heard[next] == word) {
            ++next;
        }
    }
    return next == heard.size();
}

}  // namespace

const VoiceControl::Entry* VoiceControl::find(const std::string& heard, const std::string& language,
                                              VoiceHeard::Outcome* outcome, const std::string** order) const {
    const std::pair<const std::vector<Entry>*, VoiceHeard::Outcome> lists[] = {
        {&primary_, VoiceHeard::Outcome::Primary},
        {&briefing_, VoiceHeard::Outcome::BriefingStart},
        {&commands_, VoiceHeard::Outcome::Command},
        {&global_, VoiceHeard::Outcome::NoAction}};
    for (const auto& [entries, kind] : lists) {
        for (const auto& entry : *entries) {
            if (entry.language == language && entry.spelled == heard) {
                *outcome = kind;
                return &entry;
            }
        }
    }
    if (order != nullptr) {
        if (const auto languageOrders = orders_.find(language); languageOrders != orders_.end()) {
            if (const auto found = languageOrders->second.find(heard); found != languageOrders->second.end()) {
                *order = &found->second;
                *outcome = VoiceHeard::Outcome::Order;
                return nullptr;
            }
        }
    }
    if (!allowsPartialMatch(language)) {
        return nullptr;
    }
    const auto words = wordsOf(heard);
    const Entry* found = nullptr;
    for (const auto& [entries, kind] : lists) {
        for (const auto& entry : *entries) {
            if (entry.language != language || !isPartOf(words, wordsOf(entry.spelled))) {
                continue;
            }
            if (found != nullptr && found->text != entry.text) {
                return nullptr;  // two phrases fit: the captain was not understood well enough
            }
            if (found == nullptr) {
                found = &entry;
                *outcome = kind;
            }
        }
    }
    return found;
}

std::vector<VoiceHeard> VoiceControl::poll() {
    std::vector<VoiceHeard> heard;
    if (recognizer_ == nullptr) {
        return heard;
    }
    // the microphone problem is judged by the engine from its audio; only shown while the crew listens (not muted)
    status_.microphoneProblem = status_.listening() && recognizer_->running() ? recognizer_->microphoneProblem()
                                                                             : MicrophoneProblem::None;
    for (auto& result : recognizer_->takeResults()) {
        VoiceHeard item;
        // the "[unk]" words at the ends are noise or words next to the phrase, not a reason to reject it
        item.text = withoutEdgeUnknown(result.text);
        result.unknownWords = result.unknownWords && item.text.find("[unk]") != std::string::npos;
        const std::string language = result.language.empty() ? defaultLanguage() : result.language;
        item.confidence = result.confidence;
        item.endpointDelayMs = result.endpointDelayMs;
        item.decodeMs = result.decodeMs;
        if (!status_.listening()) {
            item.outcome = VoiceHeard::Outcome::Muted;
        } else if (crewSpeaking_) {
            item.outcome = VoiceHeard::Outcome::CrewSpeaking;  // decoded just before the audio was cut off
        } else if (dictation_) {
            item.outcome = VoiceHeard::Outcome::Dictation;  // free speech: the words and their confidence do not matter
        } else if (result.unknownWords) {
            item.outcome = VoiceHeard::Outcome::Unknown;
        } else if (item.confidence < MIN_CONFIDENCE) {
            item.outcome = VoiceHeard::Outcome::LowConfidence;
        } else if (const std::string* order = nullptr; const Entry* entry = find(item.text, language, &item.outcome, &order)) {
            item.text = entry->text;  // the phrase as the code knows it, not as the model was asked for it
        } else if (order != nullptr) {
            item.text = *order;
        } else {
            // the engine may string the words of the grammar together in an order that is not a phrase of it
            item.outcome = VoiceHeard::Outcome::Unknown;
        }
        status_.lastHeard = item.describe();
        info("Voice: heard " + item.describe());
        heard.push_back(std::move(item));
    }
    return heard;
}

std::vector<std::string> VoiceControl::inputDevices() const {
    return recognizer_ != nullptr ? recognizer_->inputDevices() : std::vector<std::string>{};
}

}  // namespace vc::app
