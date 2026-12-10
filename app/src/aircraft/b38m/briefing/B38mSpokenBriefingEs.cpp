#include "B38mSpokenBriefingEs.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <set>

#include "aircraft/b38m/B38mVariables.h"
#include "application/voice/SpokenNumbersEs.h"

namespace vc::b38m {

using app::SpokenNumber;
using domain::BriefingKind;
using domain::BriefingValues;
using Words = std::vector<std::string>;
using Phrase = std::vector<std::string>;

namespace {

/** What a field parser returns: the value and how many words it took */
struct Found {
    std::string value;
    std::size_t words = 0;
};
using FieldParser = std::function<std::optional<Found>(const Words&, std::size_t)>;
using Fillers = std::set<std::string>;

bool matchesAt(const Words& words, std::size_t at, const Phrase& phrase) {
    if (at + phrase.size() > words.size()) {
        return false;
    }
    return std::equal(phrase.begin(), phrase.end(), words.begin() + static_cast<std::ptrdiff_t>(at));
}

/**
 * Looks for a keyword (one of the `triggers`), skips up to `maxSkip` filler words ("es", "a") and reads the value
 * there. A keyword that is not followed by a valid value is skipped: recognition noise or talk about something else.
 * Every valid mention sets the field, so the last one wins.
 */
void scan(const Words& words, const std::vector<Phrase>& triggers, const Fillers& fillers, std::size_t maxSkip,
          const FieldParser& parse, const std::string& key, BriefingValues& values) {
    for (std::size_t at = 0; at < words.size(); ++at) {
        for (const auto& trigger : triggers) {
            if (!matchesAt(words, at, trigger)) {
                continue;
            }
            std::size_t position = at + trigger.size();
            bool found = false;
            for (std::size_t skipped = 0; position < words.size(); ++skipped, ++position) {
                if (const auto value = parse(words, position)) {
                    values[key] = value->value;
                    at = position + value->words - 1;  // the value is not the start of another keyword
                    found = true;
                    break;
                }
                if (skipped >= maxSkip || fillers.count(words[position]) == 0) {
                    break;
                }
            }
            if (found) {
                break;
            }
        }
    }
}

std::optional<Found> numberInRange(const Words& words, std::size_t position, std::size_t maxDigits, long low,
                                   long high) {
    const auto number = app::parseSpokenNumberEs(words, position, maxDigits);
    if (!number || number->value < low || number->value > high) {
        return std::nullopt;
    }
    return Found{std::to_string(number->value), number->words};
}

FieldParser speed() {
    return [](const Words& words, std::size_t position) { return numberInRange(words, position, 3, 60, 400); };
}

FieldParser altitude(bool cruise = false) {
    return [cruise](const Words& words, std::size_t position) -> std::optional<Found> {
        const auto altitude = app::parseSpokenAltitudeEs(words, position);
        if (!altitude) {
            return std::nullopt;
        }
        std::string text = altitude->text;
        if (cruise && !altitude->flightLevel) {
            // "nivel de crucero tres cinco cero" is a flight level, "treinta y cinco mil" too: the form writes FL350
            long level = -1;
            if (altitude->feet >= 100 && altitude->feet < 1000) {
                level = altitude->feet;
            } else if (altitude->feet >= 18000 && altitude->feet % 100 == 0) {
                level = altitude->feet / 100;
            }
            if (level >= 0) {
                char buffer[8];
                std::snprintf(buffer, sizeof buffer, "FL%03ld", level);
                text = buffer;
            }
        }
        return Found{text, altitude->words};
    };
}

/** A number that must be one of the choices of the field ("flaps uno cinco" is 15, "flaps cinco uno" is 5) */
FieldParser choiceNumber(std::vector<std::string> choices) {
    return [choices = std::move(choices)](const Words& words, std::size_t position) -> std::optional<Found> {
        for (const std::size_t digits : {std::size_t{2}, std::size_t{1}}) {
            const auto number = app::parseSpokenNumberEs(words, position, digits);
            if (number && std::find(choices.begin(), choices.end(), std::to_string(number->value)) != choices.end()) {
                return Found{std::to_string(number->value), number->words};
            }
        }
        return std::nullopt;
    };
}

/** One word that maps to a value of the field */
FieldParser wordChoice(std::initializer_list<std::pair<const char*, const char*>> table) {
    std::vector<std::pair<std::string, std::string>> map(table.begin(), table.end());
    return [map](const Words& words, std::size_t position) -> std::optional<Found> {
        for (const auto& [word, value] : map) {
            if (words[position] == word) {
                return Found{value, 1};
            }
        }
        return std::nullopt;
    };
}

/** "27L", "09": a runway number of 1 to 36 with an optional side */
std::optional<Found> runway(const Words& words, std::size_t position) {
    const auto number = app::parseSpokenNumberEs(words, position, 2);
    if (!number || number->value < 1 || number->value > 36) {
        return std::nullopt;
    }
    char text[4];
    std::snprintf(text, sizeof text, "%02ld", number->value);
    Found found{text, number->words};
    if (position + found.words < words.size()) {
        const std::string& side = words[position + found.words];
        const auto is = [&side](std::initializer_list<const char*> names) {
            return std::any_of(names.begin(), names.end(), [&side](const char* name) { return side == name; });
        };
        // the Spanish words, "left/right/center" in English and what the Spanish model makes of them
        const char letter = is({"izquierda", "izquierdo", "izq", "left", "lef", "lefth", "lift", "l"})   ? 'L'
                            : is({"derecha", "derecho", "der", "right", "rait", "rite", "rigth", "r"})   ? 'R'
                            : is({"centro", "central", "center", "centre", "senter", "c"})              ? 'C'
                                                                                                        : 0;
        if (letter != 0) {
            found.value += letter;
            ++found.words;
        }
    }
    return found;
}

/** Landing elevation in feet, below sea level with "menos" */
std::optional<Found> elevation(const Words& words, std::size_t position) {
    const bool negative = words[position] == "menos" || words[position] == "negativo";
    const auto number = app::parseSpokenNumberEs(words, position + (negative ? 1 : 0), 5);
    if (!number || number->value > 15000 || (negative && number->value > 2000)) {
        return std::nullopt;
    }
    return Found{(negative && number->value != 0 ? "-" : "") + std::to_string(number->value),
                 number->words + (negative ? 1 : 0)};
}

/** The speed keywords: "uve uno", "vi uan" ... each pair is a spoken name of the letter and of the number */
std::vector<Phrase> pairs(std::initializer_list<const char*> firsts, std::initializer_list<const char*> seconds) {
    std::vector<Phrase> triggers;
    for (const char* first : firsts) {
        for (const char* second : seconds) {
            triggers.push_back({first, second});
        }
    }
    return triggers;
}

std::vector<Phrase> singles(std::initializer_list<const char*> names) {
    std::vector<Phrase> triggers;
    for (const char* name : names) {
        triggers.push_back({name});
    }
    return triggers;
}

std::vector<Phrase> join(std::vector<Phrase> first, const std::vector<Phrase>& second) {
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

/**
 * The ways the Spanish model hears the English "vi" or the Spanish "uve" before a digit ("be uno uno cuatro cinco"):
 * ordinary words, so they only count when the speed follows digit by digit (three digits): "ve uno cien" is not V1
 */
std::vector<Phrase> misheardSpeedTriggers(std::initializer_list<const char*> numbers) {
    return pairs({"be", "ve", "vi", "bi", "bee"}, numbers);
}

FieldParser speedDigitByDigit() {
    return [](const Words& words, std::size_t position) -> std::optional<Found> {
        const auto found = numberInRange(words, position, 3, 60, 400);
        if (!found || found->words != 3) {
            return std::nullopt;
        }
        for (std::size_t i = position; i < position + 3; ++i) {
            if (app::isSpokenScaleWordEs(words[i])) {
                return std::nullopt;
            }
        }
        return found;
    };
}

const Fillers COMMON_FILLERS = {"es",   "son", "sera", "seran", "a",   "de",  "del", "en",
                                "la",   "el",  "los",  "las",   "para", "con", "por", "al"};

Fillers with(std::initializer_list<const char*> extra) {
    Fillers fillers = COMMON_FILLERS;
    fillers.insert(extra.begin(), extra.end());
    return fillers;
}

bool contains(const Words& words, std::size_t from, std::size_t count, const char* word) {
    for (std::size_t i = from; i < words.size() && i < from + count; ++i) {
        if (words[i] == word) {
            return true;
        }
    }
    return false;
}

bool containsAny(const Words& words, std::size_t from, std::size_t count, std::initializer_list<const char*> names) {
    return std::any_of(names.begin(), names.end(),
                       [&](const char* name) { return contains(words, from, count, name); });
}

/** "dos y luego uno", "uno y luego dos", "uno seguido del dos": the engine starts after the keyword */
void scanStartSequence(const Words& words, BriefingValues& values) {
    const auto parse = [](const Words& w, std::size_t position) -> std::optional<Found> {
        const auto engine = [](const std::string& word) {
            return word == "uno" || word == "un" || word == "1" ? 1 : word == "dos" || word == "2" ? 2 : 0;
        };
        const int first = engine(w[position]);
        if (first == 0) {
            return std::nullopt;
        }
        static const Fillers connectors = {"y",  "luego", "despues", "entonces", "seguido", "de",     "por",
                                           "a",  "continuacion", "el", "motor", "numero", "primero", "del",
                                           "segundo"};
        static const Fillers core = {"y", "luego", "despues", "entonces", "seguido"};
        std::size_t next = position + 1;
        bool linked = false;
        for (std::size_t guard = 0; next < w.size() && connectors.count(w[next]) != 0 && guard < 6; ++guard, ++next) {
            linked = linked || core.count(w[next]) != 0;
        }
        if (!linked || next >= w.size()) {
            return std::nullopt;
        }
        const int second = engine(w[next]);
        if (second == 0 || second == first) {
            return std::nullopt;
        }
        return Found{std::to_string(first) + " then " + std::to_string(second), next + 1 - position};
    };
    scan(words, {{"secuencia", "de", "arranque"}, {"arranque"}, {"arrancamos"}, {"arrancaremos"}, {"arrancar"},
                 {"arranca"}, {"empezamos"}, {"empezaremos"}},
         {"de", "motores", "motor", "numero", "el", "la", "los", "primero", "primer", "con", "por", "es", "sera",
          "secuencia", "orden", "arranque", "arrancamos", "arrancaremos", "empezamos", "empezaremos"},
         5, parse, briefed::StartSequence, values);
}

void scanAntiIce(const Words& words, BriefingValues& values) {
    const std::vector<Phrase> triggers = {{"antihielo"}, {"antihielos"}, {"anti", "hielo"}, {"anti", "hielos"},
                                          {"antiice"},   {"anti", "ice"}, {"antiais"},       {"anti", "ais"},
                                          {"antiaice"},  {"anti", "aice"}, {"antiaiz"},      {"anti", "aiz"}};
    for (std::size_t at = 0; at < words.size(); ++at) {
        for (const auto& trigger : triggers) {
            if (!matchesAt(words, at, trigger)) {
                continue;
            }
            const std::size_t from = at + trigger.size();
            const bool negated = at > 0 && (words[at - 1] == "no" || words[at - 1] == "sin");
            std::string result = negated ? "OFF" : "";
            // the first of: off, engine(s), wing(s), both, within a few words
            for (std::size_t i = from; i < words.size() && i < from + 7 && !negated; ++i) {
                const std::string& word = words[i];
                if (word == "off" || word == "apagado" || word == "apagados" || word == "desconectado" ||
                    word == "desconectados" || word == "desactivado" || word == "no") {
                    result = "OFF";  // also "no requerido", "no necesario"
                } else if (word == "motor" || word == "motores" || word == "engine" || word == "eng") {
                    result = containsAny(words, i + 1, 3, {"ala", "alas", "wing", "wings"}) ? "ENG+WING" : "ENG";
                } else if (word == "ala" || word == "alas" || word == "ambos" || word == "ambas" || word == "wing" ||
                           word == "wings" || word == "both") {
                    result = "ENG+WING";
                }
                if (!result.empty()) {
                    break;
                }
            }
            if (!result.empty()) {
                values[briefed::AntiIce] = result;
            }
            break;
        }
    }
}

void lastFlight(const Words& words, BriefingValues& values) {
    const std::vector<Phrase> triggers = {{"ultimo", "vuelo"}, {"ultimo", "tramo"}, {"ultimo", "sector"},
                                          {"ultima", "etapa"}};
    for (std::size_t at = 0; at + 1 < words.size(); ++at) {
        const bool matches = std::any_of(triggers.begin(), triggers.end(),
                                         [&](const Phrase& trigger) { return matchesAt(words, at, trigger); });
        if (!matches) {
            continue;
        }
        std::string result;
        for (std::size_t i = at + 2; i < words.size() && i < at + 7 && result.empty(); ++i) {
            if (words[i] == "no" || words[i] == "negativo") {
                result = "NO";
            } else if (words[i] == "si" || words[i] == "afirmativo" || words[i] == "afirma") {
                result = "YES";
            }
        }
        if (result.empty()) {
            // "este no es el ultimo vuelo"
            bool negated = false;
            for (std::size_t back = 1; back <= 3 && back <= at; ++back) {
                negated = negated || words[at - back] == "no";
            }
            result = negated ? "NO" : "YES";
        }
        values["lastFlight"] = result;
    }
}

/** The type of the approach: "ils", "rnav", "aproximacion visual" ... (the weak words only next to "aproximacion") */
void approachType(const Words& words, BriefingValues& values) {
    struct Kind {
        Phrase words;
        const char* value;
        bool needsApproach;
    };
    static const std::vector<Kind> kinds = {
        {{"ils"}, "ILS", false},
        {{"i", "ele", "ese"}, "ILS", false},
        {{"i", "ele", "es"}, "ILS", false},
        {{"rnav"}, "RNAV", false},
        {{"erre", "nav"}, "RNAV", false},
        {{"ere", "nav"}, "RNAV", false},
        {{"r", "nav"}, "RNAV", false},
        {{"rnp"}, "RNAV", false},
        {{"erre", "ene", "pe"}, "RNAV", false},
        {{"ere", "ene", "pe"}, "RNAV", false},
        {{"r", "n", "p"}, "RNAV", false},
        {{"vor"}, "VOR", true},
        {{"bor"}, "VOR", true},
        {{"uve", "o", "erre"}, "VOR", true},
        {{"localizador"}, "LOC", true},
        {{"localizer"}, "LOC", true},
        {{"loc"}, "LOC", true},
        {{"ndb"}, "NDB", true},
        {{"ene", "de", "be"}, "NDB", true},
        {{"ene", "de", "ve"}, "NDB", true},
        {{"visual"}, "VISUAL", true},
    };
    for (std::size_t i = 0; i < words.size(); ++i) {
        for (const auto& kind : kinds) {
            if (!matchesAt(words, i, kind.words)) {
                continue;
            }
            const std::size_t from = i >= 2 ? i - 2 : 0;
            const bool near = containsAny(words, from, 5, {"aproximacion", "aproximaciones", "approach"});
            if (!kind.needsApproach || near) {
                values["approach"] = kind.value;
            }
        }
    }
}

}  // namespace

BriefingValues parseSpokenBriefingEs(BriefingKind kind, std::string_view transcript) {
    const Words words = app::spokenWordsEs(transcript);
    BriefingValues values;

    scan(words, {{"pista"}, {"runway"}, {"rwy"}}, with({"uso", "despegue", "aterrizaje", "numero", "utilizamos", "usamos"}),
         5, runway, "runway", values);
    const auto speedFillers = with({"velocidad", "igual", "nudos", "mas"});
    if (kind == BriefingKind::Takeoff) {
        scan(words, singles({"flaps", "flap", "flas", "flats", "flat", "plas", "plaps", "flaz"}),
             with({"ajuste", "despegue"}), 2, choiceNumber({"1", "5", "10", "15", "25"}), briefed::TakeoffFlaps, values);

        // V1: "uve uno", "v1", "vi uan" (the English way), "be uno" (b and v merge in Spanish)
        scan(words, misheardSpeedTriggers({"uno", "un"}), {}, 0, speedDigitByDigit(), "v1", values);
        scan(words, join(pairs({"uve", "ube"}, {"uno", "un", "1"}),
                         join(singles({"v1"}), pairs({"vi", "bi", "be", "uve"}, {"uan", "juan"}))),
             speedFillers, 3, speed(), "v1", values);
        // VR
        scan(words, {{"br"}}, {}, 0, speedDigitByDigit(), "vr", values);
        scan(words,
             join(pairs({"uve", "ube", "vi", "bi", "be"}, {"erre", "ere", "r", "ar"}),
                  singles({"vr", "rotacion", "rotamos", "rotar", "rotate"})),
             speedFillers, 3, speed(), "vr", values);
        // V2
        scan(words, misheardSpeedTriggers({"dos"}), {}, 0, speedDigitByDigit(), "v2", values);
        scan(words, join(pairs({"uve", "ube"}, {"dos", "2"}), join(singles({"v2"}), pairs({"vi", "bi", "be"}, {"tu", "du"}))),
             speedFillers, 3, speed(), "v2", values);

        scan(words,
             {{"inicial"}, {"subimos", "a"}, {"subiremos", "a"}, {"autorizados", "a"}, {"autorizado", "a"},
              {"ascender", "a"}, {"ascendemos", "a"}, {"ascenso", "a"}},
             with({"altitud", "ascenso", "y", "mantener", "mantenemos", "hasta"}), 3, altitude(),
             briefed::InitialAltitude, values);
        scan(words, {{"crucero"}}, with({"altitud", "nivel", "vuelo", "y"}), 3, altitude(true),
             briefed::CruiseAltitude, values);
        scan(words,
             {{"qnh"}, {"q", "n", "h"}, {"cu", "ene", "hache"}, {"cu", "ene", "ache"}, {"cu", "n", "h"},
              {"cu", "ene", "h"}, {"altimetro"}, {"presion"}},
             with({"ajustado", "puesto", "hectopascales"}), 2,
             [](const Words& w, std::size_t p) { return numberInRange(w, p, 4, 900, 1100); }, briefed::Qnh, values);
        scan(words, singles({"packs", "pack", "paks", "pas"}), with({"despegue", "normal", "estan", "van", "los"}), 3,
             wordChoice({{"off", "OFF"},          {"of", "OFF"},           {"apagados", "OFF"},   {"apagado", "OFF"},
                         {"apagadas", "OFF"},     {"desconectados", "OFF"}, {"desconectado", "OFF"},
                         {"on", "ON"},            {"conectados", "ON"},     {"conectado", "ON"},   {"encendidos", "ON"},
                         {"encendido", "ON"},     {"auto", "ON"},           {"automatico", "ON"},  {"automaticos", "ON"}}),
             briefed::TakeoffPacks, values);
        std::vector<Phrase> elevationTriggers;
        for (const char* of : {"del", "de"}) {
            for (const char* what : {"destino", "campo", "aterrizaje", "aeropuerto"}) {
                elevationTriggers.push_back({"elevacion", of, what});
            }
        }
        elevationTriggers.push_back({"elevacion", "destino"});
        elevationTriggers.push_back({"elevacion", "campo"});
        scan(words, elevationTriggers, COMMON_FILLERS, 2, elevation, briefed::LandingElevation, values);
        scanStartSequence(words, values);
        scanAntiIce(words, values);
    } else {
        approachType(words, values);
        scan(words,
             {{"minimos"}, {"minimo"}, {"altitud", "de", "decision"}, {"altura", "de", "decision"},
              {"altitud", "decision"}, {"altura", "decision"}, {"da"}, {"dh"}, {"mda"}},
             with({"altitud", "altura", "barometrica", "radio", "radioaltimetro"}), 3,
             [](const Words& w, std::size_t p) -> std::optional<Found> {
                 auto found = numberInRange(w, p, 4, 50, 3000);
                 if (found && p + found->words < w.size() && (w[p + found->words] == "pies" || w[p + found->words] == "ft")) {
                     ++found->words;
                 }
                 return found;
             },
             "minimums", values);
        scan(words, singles({"flaps", "flap", "flas", "flats", "flat", "plas", "plaps", "flaz"}),
             with({"ajuste", "aterrizaje"}), 2, choiceNumber({"30", "40"}), briefed::LandingFlaps, values);
        scan(words,
             {{"autobrake"}, {"autobrakes"}, {"auto", "brake"}, {"autofreno"}, {"autofrenos"}, {"auto", "freno"},
              {"auto", "frenos"}, {"autobreik"}, {"auto", "breik"}, {"otobreik"}, {"oto", "breik"}, {"otobrake"},
              {"autobreic"}, {"auto", "breic"}, {"otobreic"}, {"oto", "breic"}, {"freno", "automatico"},
              {"frenos", "automaticos"}},
             with({"posicion", "nivel", "ajuste", "puesto"}), 3,
             wordChoice({{"uno", "1"},  {"un", "1"},      {"1", "1"},       {"dos", "2"},     {"2", "2"},
                         {"tres", "3"}, {"3", "3"},       {"max", "MAX"},   {"maximo", "MAX"}, {"maxim", "MAX"},
                         {"maximum", "MAX"}}),
             briefed::Autobrake, values);
        scan(words,
             {{"vref"}, {"uve", "ref"}, {"ube", "ref"}, {"vi", "ref"}, {"be", "ref"}, {"uve", "referencia"},
              {"vi", "referencia"}, {"velocidad", "de", "referencia"}, {"velocidad", "de", "aproximacion"}},
             speedFillers, 3, speed(), "vref", values);
        scan(words,
             {{"motor", "y", "al", "aire"}, {"al", "aire"}, {"aproximacion", "frustrada"}, {"frustrada"},
              {"go", "around"}},
             with({"altitud", "ascender", "ascendemos", "subimos", "subir", "mantenemos", "mantener", "linea", "recta",
                   "nivel", "inicialmente", "estandar", "hasta", "rumbo", "pista", "directo", "directamente", "y"}),
             6, altitude(), "goAroundAltitude", values);
        lastFlight(words, values);
    }
    return values;
}

}  // namespace vc::b38m
