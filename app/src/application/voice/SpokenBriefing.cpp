#include "application/voice/SpokenBriefing.h"
#include <algorithm>

#include <string>
#include <vector>

#include "application/voice/SpokenNumbers.h"
#include "application/voice/SpokenNumbersEs.h"

namespace vc::app {

namespace {

bool containsRun(const std::vector<std::string>& words, const std::vector<std::string>& run) {
    for (std::size_t i = 0; i + run.size() <= words.size(); ++i) {
        if (std::equal(run.begin(), run.end(), words.begin() + static_cast<std::ptrdiff_t>(i))) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool endsBriefingDictation(std::string_view text) {
    return endsBriefingDictation(text, "en");
}

bool endsBriefingDictation(std::string_view text, std::string_view language) {
    if (language == "es") {
        const auto words = spokenWordsEs(text);
        if (words.empty()) {
            return false;
        }
        return containsRun(words, {"alguna", "pregunta"}) || containsRun(words, {"algunas", "preguntas"}) ||
               words.back() == "pregunta" || words.back() == "preguntas" || containsRun(words, {"eso", "es", "todo"}) ||
               containsRun(words, {"fin", "del", "briefing"}) || containsRun(words, {"fin", "de", "briefing"}) ||
               containsRun(words, {"fin", "del", "brifin"});
    }
    const auto words = spokenWords(text);
    if (words.empty()) {
        return false;
    }
    return containsRun(words, {"any", "questions"}) || words.back() == "questions" ||
           containsRun(words, {"that's", "all"}) || containsRun(words, {"thats", "all"}) ||
           containsRun(words, {"that", "is", "all"}) || containsRun(words, {"end", "of", "briefing"}) ||
           containsRun(words, {"end", "of", "the", "briefing"});
}

bool cancelsBriefingDictation(std::string_view text) {
    return cancelsBriefingDictation(text, "en");
}

bool cancelsBriefingDictation(std::string_view text, std::string_view language) {
    if (language == "es") {
        const auto words = spokenWordsEs(text);
        return containsRun(words, {"cancela", "briefing"}) || containsRun(words, {"cancela", "el", "briefing"}) ||
               containsRun(words, {"cancelar", "briefing"}) || containsRun(words, {"cancelar", "el", "briefing"});
    }
    const auto words = spokenWords(text);
    return containsRun(words, {"cancel", "briefing"}) || containsRun(words, {"cancel", "the", "briefing"});
}

}  // namespace vc::app
