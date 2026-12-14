#include "A32xSpokenBriefingEs.h"

#include <cstdio>

#include "A32xBriefingScan.h"
#include "application/voice/SpokenNumbersEs.h"

namespace vc::a32x {

using domain::BriefingKind;
using domain::BriefingValues;
using namespace briefscan;

namespace {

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

FieldParser altitude(bool feetOnly = false) {
    return [feetOnly](const Words& words, std::size_t position) -> std::optional<Found> {
        const auto altitude = app::parseSpokenAltitudeEs(words, position);
        if (!altitude || (feetOnly && altitude->flightLevel)) {
            return std::nullopt;
        }
        return Found{altitude->text, altitude->words};
    };
}


/** The transition level as the flight level number ("70" is FL070): "flight level seven zero" or just "seven zero" */
FieldParser transitionLevel() {
    return [](const Words& words, std::size_t position) -> std::optional<Found> {
        if (const auto level = altitude()(words, position); level && level->value.starts_with("FL")) {
            return Found{std::to_string(std::stol(level->value.substr(2))), level->words};
        }
        return numberInRange(words, position, 3, 10, 600);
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
        // the Spanish words, "left/right/center" in English and what the Spanish model makes of them
        const char letter = isAny(side, {"izquierda", "izquierdo", "izq", "left", "lef", "lefth", "lift", "l"})  ? 'L'
                            : isAny(side, {"derecha", "derecho", "der", "right", "rait", "rite", "rigth", "r"})  ? 'R'
                            : isAny(side, {"centro", "central", "center", "centre", "senter", "c"})             ? 'C'
                                                                                                                : 0;
        if (letter != 0) {
            found.value += letter;
            ++found.words;
        }
    }
    return found;
}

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

/** The ways the Spanish model hears the English "vi" or the Spanish "uve" before a speed said digit by digit */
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

const Fillers COMMON_FILLERS = {"es",  "son", "sera", "seran", "a",   "de",  "del", "en",
                                "la",  "el",  "los",  "las",   "para", "con", "por", "al"};

Fillers with(std::initializer_list<const char*> extra) { return merged(COMMON_FILLERS, extra); }

/** FLEX: "flex cincuenta y ocho", "flex cinco ocho", "temperatura flex cincuenta y ocho grados"; TOGA without it */
void scanFlex(const Words& words, BriefingValues& values) {
    scan(words, singles({"flex", "fles", "flecs", "fleks", "flexible"}),
         with({"temperatura", "temp", "grados", "de", "despegue"}), 3,
         [](const Words& w, std::size_t p) -> std::optional<Found> {
             auto found = numberInRange(w, p, 2, 30, 80);
             if (found && p + found->words < w.size() && w[p + found->words] == "grados") {
                 ++found->words;
             }
             return found;
         },
         "flex", values);
    if (values.count("flex") == 0) {
        for (std::size_t i = 0; i < words.size(); ++i) {
            if ((words[i] == "toga" || words[i] == "toca") && !(i > 0 && (words[i - 1] == "no" || words[i - 1] == "sin"))) {
                values["flex"] = "TOGA";
            }
        }
    }
}

/** The anti-ice after start: "antihielo apagado", "antihielo motores", "antihielo motores y alas" (as the 737 parser does) */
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
                values["antiIce"] = result;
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

// the CONF: Spanish numbers, and the English ones the way a Spanish speaker's model writes them ("conf uan plas ef")
const std::vector<std::string> ONES = {"uno", "un", "1", "uan", "juan"};
const std::vector<std::string> TWOS = {"dos", "2", "tu", "du"};
const std::vector<std::string> THREES = {"tres", "3", "zri", "tri", "sri"};
const std::vector<std::string> PLUS = {"mas", "y", "con", "plus", "plas"};
const std::vector<std::string> EFFE = {"efe", "f", "ef", "ese", "flaps", "flap"};
const std::vector<std::string> FULL = {"full", "completo", "completos", "ful", "fuel", "maximo"};

std::vector<Phrase> confTriggers() {
    return singles({"conf", "confi", "config", "configuracion", "konf", "flaps", "flap", "flas", "flats", "plas",
                    "plaps", "flaz"});
}

}  // namespace

BriefingValues parseSpokenBriefingEs(BriefingKind kind, std::string_view transcript) {
    const Words words = app::spokenWordsEs(transcript);
    BriefingValues values;

    scan(words, {{"pista"}, {"runway"}, {"rwy"}},
         with({"uso", "despegue", "aterrizaje", "numero", "utilizamos", "usamos"}), 5, runway, "runway", values);
    const auto speedFillers = with({"velocidad", "igual", "nudos", "mas"});
    if (kind == BriefingKind::Takeoff) {
        scan(words, confTriggers(), with({"ajuste", "despegue", "configuracion"}), 2,
             confParser(false, ONES, TWOS, THREES, PLUS, EFFE, FULL), "conf", values);
        scanFlex(words, values);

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
        scan(words,
             join(pairs({"uve", "ube"}, {"dos", "2"}), join(singles({"v2"}), pairs({"vi", "bi", "be"}, {"tu", "du"}))),
             speedFillers, 3, speed(), "v2", values);

        scan(words,
             {{"inicial"}, {"subimos", "a"}, {"subiremos", "a"}, {"autorizados", "a"}, {"autorizado", "a"},
              {"ascender", "a"}, {"ascendemos", "a"}, {"ascenso", "a"}},
             with({"altitud", "ascenso", "y", "mantener", "mantenemos", "hasta"}), 3, altitude(),
             "initialAltitude", values);
        scan(words, {{"altitud", "de", "transicion"}, {"altitud", "transicion"}, {"transicion"}},
             with({"altitud"}), 2, altitude(true), "transitionAltitude", values);
        scan(words, singles({"packs", "pack", "paks", "pas"}), with({"despegue", "normal", "estan", "van", "los"}), 3,
             wordChoice({{"off", "OFF"},          {"of", "OFF"},           {"apagados", "OFF"},   {"apagado", "OFF"},
                         {"apagadas", "OFF"},     {"desconectados", "OFF"}, {"desconectado", "OFF"},
                         {"on", "ON"},            {"conectados", "ON"},     {"conectado", "ON"},   {"encendidos", "ON"},
                         {"encendido", "ON"},     {"auto", "ON"},           {"automatico", "ON"},  {"automaticos", "ON"}}),
             "packs", values);
        scanAntiIce(words, values);
    } else {
        approachType(words, values);
        scan(words, {{"nivel", "de", "transicion"}, {"nivel", "transicion"}}, with({"nivel", "vuelo"}), 3,
             transitionLevel(), "transitionLevel", values);
        scan(words,
             {{"minimos"}, {"minimo"}, {"altitud", "de", "decision"}, {"altura", "de", "decision"},
              {"altitud", "decision"}, {"altura", "decision"}, {"da"}, {"dh"}, {"mda"}},
             with({"altitud", "altura", "barometrica", "radio", "radioaltimetro"}), 3,
             [](const Words& w, std::size_t p) -> std::optional<Found> {
                 auto found = numberInRange(w, p, 4, 50, 3000);
                 if (found && p + found->words < w.size() &&
                     (w[p + found->words] == "pies" || w[p + found->words] == "ft")) {
                     ++found->words;
                 }
                 return found;
             },
             "minimums", values);
        scan(words, confTriggers(), with({"ajuste", "aterrizaje", "configuracion"}), 2,
             confParser(true, ONES, TWOS, THREES, PLUS, EFFE, FULL), "conf", values);
        scan(words,
             {{"autobrake"}, {"autobrakes"}, {"auto", "brake"}, {"autofreno"}, {"autofrenos"}, {"auto", "freno"},
              {"auto", "frenos"}, {"autobreik"}, {"auto", "breik"}, {"otobreik"}, {"oto", "breik"}, {"otobrake"},
              {"autobreic"}, {"auto", "breic"}, {"otobreic"}, {"oto", "breic"}, {"freno", "automatico"},
              {"frenos", "automaticos"}},
             with({"posicion", "nivel", "ajuste", "puesto"}), 3,
             wordChoice({{"bajo", "LO"},   {"baja", "LO"},   {"low", "LO"},     {"lo", "LO"},    {"lou", "LO"},
                         {"medio", "MED"}, {"media", "MED"}, {"medium", "MED"}, {"med", "MED"},  {"mid", "MED"},
                         {"max", "MAX"},   {"maximo", "MAX"}, {"maxim", "MAX"}, {"maximum", "MAX"}}),
             "autobrake", values);
        scan(words,
             {{"vapp"}, {"uve", "app"}, {"ube", "app"}, {"vi", "app"}, {"be", "app"}, {"uve", "ap"}, {"vi", "ap"},
              {"uve", "ape"}, {"velocidad", "de", "aproximacion"}},
             speedFillers, 3, speed(), "vapp", values);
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

}  // namespace vc::a32x
