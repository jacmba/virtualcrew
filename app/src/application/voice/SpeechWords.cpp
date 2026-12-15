#include "application/voice/SpeechWords.h"

#include <algorithm>
#include <array>
#include <set>

#include "application/voice/SpeechText.h"

namespace vc::app {

namespace {

const std::vector<std::string>& english() {
    static const std::vector<std::string> value = {"en"};
    return value;
}

const std::vector<std::string> GLOBAL_EN = {"say again", "stand by"};
const std::vector<std::string> GLOBAL_ES = {"repite", "repite por favor", "espera", "un momento"};

}  // namespace

std::vector<std::string> wordsOf(const std::string& text) {
    std::vector<std::string> words;
    std::size_t start = 0;
    while (start < text.size()) {
        auto end = text.find(' ', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        if (end > start) {
            words.push_back(text.substr(start, end - start));
        }
        start = end + 1;
    }
    return words;
}

namespace {

const std::map<std::string, std::string> NO_SPELLINGS;

// Words of the Spanish phrases that the small Spanish model (vosk-model-small-es-0.42) does not have, and the words it
// has that sound the same. "flaps", "aerofrenos", "reversas" are said by the captain ("Flaps cinco"); "pumps" is the
// English of a response said among Spanish numbers. Found with scripts/vosk_oov.py.
const std::map<std::string, std::string> SPELLINGS_ES = {
    {"flaps", "flap"},        {"pumps", "pump"},   {"reversas", "reversa"}, {"aerofrenos", "aero frenos"},
    {"rnav", "erre nav"},     {"ndb", "ene de be"},
};

// English words that the Spanish model has as they are (or through SPELLINGS_ES), found with scripts/vosk_oov.py
const std::set<std::string> HEARS_ENGLISH_ES = {"green", "light", "on", "off", "set", "up", "down", "auto", "max",
                                                "vee",   "ref",   "clear", "cut", "check", "pumps", "flaps"};

const std::set<std::string> NUMBER_WORDS_ES = {
    "cero",      "uno",      "un",        "dos",       "tres",        "cuatro",     "cinco",       "seis",
    "siete",     "ocho",     "nueve",     "diez",      "once",        "doce",       "trece",       "catorce",
    "quince",    "dieciséis", "diecisiete", "dieciocho", "diecinueve",  "veinte",     "veintiuno",   "veintidós",
    "veintitrés", "veinticuatro", "veinticinco", "veintiséis", "veintisiete", "veintiocho", "veintinueve",
    "treinta",   "cuarenta", "cincuenta", "sesenta",   "setenta",     "ochenta",    "noventa",     "y",
    "cien",      "ciento",   "doscientos", "trescientos", "cuatrocientos", "quinientos", "seiscientos",
    "setecientos", "ochocientos", "novecientos", "mil",  "coma",        "kilos"};

}  // namespace

bool hasSpeechWords(const std::string& language) {
    return language == "en" || language == "es";
}

std::vector<std::string> recognitionLanguages(const std::string& voiceLanguage) {
    if (voiceLanguage == "es") {
        return {"es", "en"};
    }
    return english();
}

const std::vector<std::string>& globalVoicePhrases(const std::string& language) {
    return language == "es" ? GLOBAL_ES : GLOBAL_EN;
}

bool isGlobalVoicePhrase(const std::string& text) {
    return std::find(GLOBAL_EN.begin(), GLOBAL_EN.end(), text) != GLOBAL_EN.end() ||
           std::find(GLOBAL_ES.begin(), GLOBAL_ES.end(), text) != GLOBAL_ES.end();
}

namespace {

/** The names of the briefing in Spanish, the main one first: "de salida" or "de despegue", "de aproximación" or "de llegada" */
std::vector<std::string> briefingNamesEs(bool departure) {
    return departure ? std::vector<std::string>{"salida", "despegue"}
                     : std::vector<std::string>{"aproximación", "llegada"};
}

}  // namespace

std::vector<std::string> briefingStartPhrases(const std::string& language, bool departure) {
    if (language == "es") {
        // the briefing has two names each: de salida or de despegue, de aproximación or de llegada
        std::vector<std::string> phrases;
        for (const auto& name : briefingNamesEs(departure)) {
            for (const char* opening : {"preparado para el briefing de ", "listo para el briefing de ",
                                        "estás preparado para el briefing de ", "estás listo para el briefing de "}) {
                phrases.push_back(opening + name);
            }
        }
        return phrases;
    }
    const std::string name = departure ? "departure" : "approach";
    return {"are you ready for the " + name + " briefing", "ready for the " + name + " briefing"};
}

BriefingCompletion briefingCompletion(const std::string& language, bool departure) {
    if (language == "es") {
        const auto names = briefingNamesEs(departure);
        BriefingCompletion completion{"briefing de " + names.front() + " completado", {}};
        for (const auto& name : names) {
            for (const char* ending : {" completado", " completo"}) {
                if (const auto form = "briefing de " + name + ending; form != completion.say) {
                    completion.alsoAccepted.push_back(form);
                }
            }
        }
        return completion;
    }
    const std::string name = departure ? "departure" : "approach";
    return {name + " briefing complete", {name + " briefing completed"}};
}

std::string anyQuestionsPhrase(const std::string& language) {
    return language == "es" ? "alguna pregunta" : "any questions";
}

std::string numberWord(const std::string& language, const std::string& phraseId) {
    static const std::map<std::string, std::string> EN = {
        {"numZero", "zero"},       {"numOne", "one"},         {"numTwo", "two"},        {"numThree", "three"},
        {"numFour", "four"},       {"numFive", "five"},       {"numSix", "six"},        {"numSeven", "seven"},
        {"numEight", "eight"},     {"numNine", "nine"},       {"numThousand", "thousand"},
        {"numHundreds1", "one hundred"},   {"numHundreds2", "two hundred"},   {"numHundreds3", "three hundred"},
        {"numHundreds4", "four hundred"},  {"numHundreds5", "five hundred"},  {"numHundreds6", "six hundred"},
        {"numHundreds7", "seven hundred"}, {"numHundreds8", "eight hundred"}, {"numHundreds9", "nine hundred"}};
    static const std::map<std::string, std::string> ES = {
        {"numZero", "cero"},       {"numOne", "uno"},         {"numTwo", "dos"},        {"numThree", "tres"},
        {"numFour", "cuatro"},     {"numFive", "cinco"},      {"numSix", "seis"},       {"numSeven", "siete"},
        {"numEight", "ocho"},      {"numNine", "nueve"},      {"numThousand", "mil"},
        {"numHundreds1", "cien"},          {"numHundreds2", "doscientos"},    {"numHundreds3", "trescientos"},
        {"numHundreds4", "cuatrocientos"}, {"numHundreds5", "quinientos"},    {"numHundreds6", "seiscientos"},
        {"numHundreds7", "setecientos"},   {"numHundreds8", "ochocientos"},   {"numHundreds9", "novecientos"}};
    const auto& table = language == "es" ? ES : EN;
    const auto found = table.find(phraseId);
    return found != table.end() ? found->second : phraseId;
}

std::string kilosWord(const std::string& language) {
    return language == "es" ? "kilos" : "kilograms";
}

bool isNumberWord(const std::string& language, const std::string& word) {
    return language == "es" && NUMBER_WORDS_ES.count(word) > 0;
}

const std::map<std::string, std::string>& recognitionSpellings(const std::string& language) {
    return language == "es" ? SPELLINGS_ES : NO_SPELLINGS;
}

std::string recognitionSpelling(const std::string& language, const std::string& normalizedPhrase) {
    const auto& table = recognitionSpellings(language);
    if (table.empty()) {
        return normalizedPhrase;
    }
    std::string result;
    for (const auto& word : wordsOf(normalizedPhrase)) {
        const auto found = table.find(word);
        result += (result.empty() ? "" : " ") + (found != table.end() ? found->second : word);
    }
    return result;
}

bool hearsForeignWord(const std::string& language, const std::string& word) {
    return language == "es" && HEARS_ENGLISH_ES.count(word) > 0;
}

bool allowsPartialMatch(const std::string& language) {
    return language == "es";
}

std::string withoutEdgeUnknown(const std::string& heard) {
    static const std::string UNKNOWN = "[unk]";
    auto words = wordsOf(heard);
    std::size_t first = 0;
    std::size_t last = words.size();
    while (first < last && words[first] == UNKNOWN) {
        ++first;
    }
    while (last > first && words[last - 1] == UNKNOWN) {
        --last;
    }
    if (last - first < 2 || (first == 0 && last == words.size())) {
        return heard;
    }
    std::string result;
    for (auto i = first; i < last; ++i) {
        result += (result.empty() ? "" : " ") + words[i];
    }
    return result;
}

std::vector<RecognizedPhrase> actionLabelVariants(const std::string& normalizedLabel, const std::string& voiceLanguage) {
    std::vector<RecognizedPhrase> variants;
    if (normalizedLabel == "flight control check") {
        for (const char* form : {"flight controls check", "flight control checked", "flight controls checked",
                                 "control check", "controls check"}) {
            variants.emplace_back(form, "en");
        }
        if (voiceLanguage == "es") {
            for (const char* form : {"prueba de mandos", "prueba de controles", "prueba de mandos de vuelo",
                                     "prueba de controles de vuelo"}) {
                variants.emplace_back(form, "es");
            }
        }
    } else if (normalizedLabel == "brake check") {
        // also what the recognizer makes of a repeated or run-together word ("brake brake check" in the flight of 2026-12-13)
        for (const char* form : {"brakes check", "brake checked", "brakes checked", "brake brake check", "brakes brake check",
                                 "brake brakes check", "brakes brakes check", "brake check check", "brake brake checked",
                                 "brake brake", "brakes brakes"}) {
            variants.emplace_back(form, "en");
        }
        if (voiceLanguage == "es") {
            for (const char* form : {"prueba de frenos", "prueba de freno"}) {
                variants.emplace_back(form, "es");
            }
        }
    }
    return variants;
}

std::vector<RecognizedPhrase> orderPhraseVariants(const std::string& phraseId, const std::string& voiceLanguage) {
    std::vector<RecognizedPhrase> variants;
    if (phraseId == "takeoff" && voiceLanguage == "es") {
        variants.emplace_back("takeoff", "en");
    }
    if (phraseId == "minimumsContinue" && voiceLanguage == "es") {
        variants.emplace_back("sigo", "es");  // "a la vista, sigo" or just "sigo"
    }
    return variants;
}

std::vector<std::string> startFlightPhrases(const std::string& language) {
    if (language == "es") {
        return {"vamos al lío", "empecemos"};
    }
    return {"let's get started"};
}

RecognizedPhrase recognitionForm(const std::string& normalizedText, const WordLanguages& known,
                             const std::string& voiceLanguage) {
    const auto words = wordsOf(normalizedText);
    std::vector<std::string> languages;
    for (const auto& word : words) {
        const auto found = known.find(word);
        if (voiceLanguage != "es" && voiceLanguage != "en") {
            languages.push_back(found != known.end() ? found->second : voiceLanguage);
        } else if (found != known.end()) {
            languages.push_back(found->second);
        } else {
            languages.push_back(isNumberWord(voiceLanguage, word) ? voiceLanguage : "en");
        }
    }
    if (words.empty()) {
        return RecognizedPhrase(normalizedText, voiceLanguage);
    }
    if (std::all_of(languages.begin(), languages.end(), [&](const std::string& l) { return l == languages.front(); })) {
        return RecognizedPhrase(normalizedText, languages.front());
    }
    // two languages: the language of the numbers (the voice language) listens, with the other words as it hears them
    std::string dominant = languages.front();
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (isNumberWord(voiceLanguage, words[i])) {
            dominant = voiceLanguage;
            break;
        }
    }
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (languages[i] != dominant && !hearsForeignWord(dominant, words[i])) {
            return RecognizedPhrase(normalizedText, dominant, false);
        }
    }
    return RecognizedPhrase(normalizedText, dominant);
}

}  // namespace vc::app
