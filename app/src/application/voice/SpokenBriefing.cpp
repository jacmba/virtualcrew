#include "application/voice/SpokenBriefing.h"
#include <algorithm>

#include <string>
#include <vector>

#include "application/voice/SpokenNumbers.h"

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
    const auto words = spokenWords(text);
    return containsRun(words, {"cancel", "briefing"}) || containsRun(words, {"cancel", "the", "briefing"});
}

}  // namespace vc::app
