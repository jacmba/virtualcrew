#include "application/voice/SpokenAutoflightOrder.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <optional>
#include <set>

#include "application/voice/SpeechText.h"
#include "application/voice/SpokenNumbers.h"
#include "application/voice/SpokenNumbersEs.h"

namespace vc::app {

namespace {

using domain::AutoflightMode;
using domain::AutoflightOrder;
using Result = SpokenAutoflight::Result;
using Words = std::vector<std::string>;

bool contains(const std::set<std::string>& set, const std::string& word) {
    return set.count(word) != 0;
}

Words slice(const Words& words, std::size_t from, std::size_t to) {
    return Words(words.begin() + static_cast<std::ptrdiff_t>(std::min(from, words.size())),
                 words.begin() + static_cast<std::ptrdiff_t>(std::min(to, words.size())));
}

std::string join(const Words& words) {
    std::string text;
    for (const auto& word : words) {
        text += (text.empty() ? "" : " ") + word;
    }
    return text;
}

SpokenAutoflight notAnOrder() {
    return {};
}

SpokenAutoflight invalid(std::string reason) {
    SpokenAutoflight parsed;
    parsed.result = Result::Invalid;
    parsed.reason = std::move(reason);
    return parsed;
}

/** The order, if its value fits (see domain::autoflight::rangeError) */
SpokenAutoflight order(AutoflightOrder value) {
    if (auto error = domain::autoflight::rangeError(value); !error.empty()) {
        return invalid(std::move(error));
    }
    SpokenAutoflight parsed;
    parsed.result = Result::Order;
    parsed.order = value;
    return parsed;
}

// --- modes -----------------------------------------------------------------------------------------------------------

/** The names of the modes as the FMA calls them, said by English and Spanish pilots alike (the words as the recognizers write them) */
const std::map<std::string, AutoflightMode>& modeNames() {
    static const std::map<std::string, AutoflightMode> names = [] {
        std::map<std::string, AutoflightMode> map;
        const auto add = [&map](AutoflightMode mode, std::initializer_list<const char*> phrases) {
            for (const char* phrase : phrases) {
                map[phrase] = mode;
            }
        };
        add(AutoflightMode::Approach, {"approach", "approach mode", "approach on", "approach arm", "arm approach",
                                       "engage approach", "app", "appr", "a p p", "a p p r"});
        add(AutoflightMode::Localizer, {"localizer", "localiser", "localizer mode", "localizer on", "localizer arm",
                                        "arm localizer", "engage localizer", "loc", "loc mode", "l o c", "vor loc",
                                        "v o r loc", "vorloc", "vor localizer", "v o r localizer"});
        add(AutoflightMode::AutopilotOn, {"autopilot", "autopilot on", "autopilot engage", "autopilot engaged",
                                          "engage autopilot", "engage the autopilot", "autopilot in", "command a",
                                          "cmd a", "c m d a", "command alpha", "ap on", "a p on", "engage ap",
                                          "engage a p", "autopilot a"});
        add(AutoflightMode::AutopilotOff, {"autopilot off", "autopilot disengage", "disengage autopilot",
                                           "disengage the autopilot", "autopilot disconnect", "disconnect autopilot",
                                           "autopilot out", "ap off", "a p off", "disengage ap", "disengage a p"});
        add(AutoflightMode::AutothrottleOn,
            {"autothrottle", "autothrottle on", "autothrottle arm", "autothrottle armed", "arm autothrottle",
             "auto throttle", "auto throttle on", "auto throttle arm", "arm auto throttle", "autothrust",
             "autothrust on", "autothrust arm", "arm autothrust", "engage autothrust", "auto thrust", "auto thrust on",
             "auto thrust arm", "arm auto thrust", "a t arm", "a t on", "at arm", "athr on", "a thr on", "a t h r on"});
        add(AutoflightMode::AutothrottleOff,
            {"autothrottle off", "disengage autothrottle", "auto throttle off", "disengage auto throttle",
             "autothrust off", "disengage autothrust", "auto thrust off", "disengage auto thrust", "a t off", "at off",
             "athr off", "a thr off", "a t arm off"});
        add(AutoflightMode::Lnav, {"l nav", "el nav", "lnav", "l nav on", "l nav engage", "engage l nav",
                                   "lateral navigation", "engage lnav", "lnav on"});
        add(AutoflightMode::Vnav, {"v nav", "vee nav", "be nav", "vnav", "v nav on", "v nav engage", "engage v nav",
                                   "vertical navigation", "engage vnav", "vnav on"});
        add(AutoflightMode::LevelChange, {"level change", "level change on", "engage level change", "lvl chg",
                                          "lvl change", "level chg", "l v l c h g", "lvl chg on"});
        add(AutoflightMode::HeadingSelect, {"heading select", "heading sel", "hdg sel", "hdg select", "heading select on",
                                            "engage heading select"});
        add(AutoflightMode::VerticalSpeedMode, {"vertical speed", "vertical speed mode", "vertical speed on", "v s",
                                                "vs", "v s mode", "vs mode", "v s on", "engage v s"});
        add(AutoflightMode::Autopilot1On, {"autopilot one", "autopilot one on", "autopilot one engage",
                                           "engage autopilot one", "ap one", "ap one on", "a p one", "a p one on"});
        add(AutoflightMode::Autopilot1Off, {"autopilot one off", "disengage autopilot one", "ap one off",
                                            "a p one off"});
        add(AutoflightMode::Autopilot2On, {"autopilot two", "autopilot two on", "autopilot two engage",
                                           "engage autopilot two", "ap two", "ap two on", "a p two", "a p two on"});
        add(AutoflightMode::Autopilot2Off, {"autopilot two off", "disengage autopilot two", "ap two off",
                                            "a p two off"});
        add(AutoflightMode::ManagedSpeed, {"managed speed", "speed managed", "push speed", "speed push",
                                           "push speed knob"});
        add(AutoflightMode::SelectedSpeed, {"selected speed", "speed selected", "pull speed", "speed pull",
                                            "pull speed knob"});
        add(AutoflightMode::ManagedHeading, {"managed heading", "heading managed", "push heading", "heading push",
                                             "push heading knob"});
        add(AutoflightMode::SelectedHeading, {"selected heading", "heading selected", "pull heading", "heading pull",
                                              "pull heading knob"});
        add(AutoflightMode::ManagedAltitude, {"managed altitude", "altitude managed", "push altitude", "altitude push",
                                              "managed climb", "managed descent", "push altitude knob"});
        add(AutoflightMode::OpenClimb, {"open climb", "open climb mode", "pull altitude", "altitude pull",
                                        "pull altitude knob"});
        add(AutoflightMode::OpenDescent, {"open descent", "open descent mode"});
        add(AutoflightMode::Expedite, {"expedite", "expedite climb", "expedite descent", "expedite mode",
                                       "engage expedite", "exped"});
        return map;
    }();
    return names;
}

std::optional<AutoflightMode> modeOf(const Words& words) {
    const auto found = modeNames().find(join(words));
    if (found == modeNames().end()) {
        return std::nullopt;
    }
    return found->second;
}

SpokenAutoflight modeOrder(AutoflightMode mode) {
    SpokenAutoflight parsed;
    parsed.result = Result::Order;
    parsed.order = AutoflightOrder::ofMode(mode);
    return parsed;
}

// --- numbers ---------------------------------------------------------------------------------------------------------

/** The rest of the words are all a unit or a polite word (nothing else may follow an order) */
bool onlyFillerFrom(const Words& words, std::size_t from, const std::set<std::string>& fillers) {
    for (std::size_t i = from; i < words.size(); ++i) {
        if (!contains(fillers, words[i])) {
            return false;
        }
    }
    return true;
}

const std::set<std::string> TRAILING_EN = {"please", "thanks", "thank", "you", "now", "degrees", "degree", "knots",
                                           "knot", "kts", "feet", "foot", "ft", "fpm", "per", "minute", "captain",
                                           "set"};
const std::set<std::string> TRAILING_ES = {"por", "favor", "gracias", "ya", "grados", "grado", "nudos", "nudo",
                                           "pies", "pie", "minuto", "fpm", "capitan", "ahora"};

/** "one five hundred" is 1500, "fifteen hundred" 1500, "one thousand five hundred" 1500 */
std::optional<std::pair<long, std::size_t>> hundredsValue(const Words& words, std::size_t from, bool spanish) {
    const auto number = spanish ? parseSpokenNumberEs(words, from, 5) : parseSpokenNumber(words, from, 5);
    if (!number) {
        return std::nullopt;
    }
    long value = number->value;
    std::size_t used = number->words;
    // digits then "hundred": "one five hundred"
    if (!spanish && from + used < words.size() && words[from + used] == "hundred" && value >= 1 && value <= 99) {
        value *= 100;
        ++used;
    }
    return std::pair<long, std::size_t>{value, used};
}

/** Mach after "mach": "point seven eight", "zero point seven eight", "seven eight", "point eight" */
SpokenAutoflight parseMach(const Words& words, std::size_t from, bool spanish) {
    const std::set<std::string> points = spanish ? std::set<std::string>{"punto", "coma"}
                                                 : std::set<std::string>{"point", "decimal"};
    std::size_t i = from;
    if (i + 1 < words.size() && (words[i] == "zero" || words[i] == "cero") && contains(points, words[i + 1])) {
        ++i;
    }
    bool point = false;
    if (i < words.size() && contains(points, words[i])) {
        point = true;
        ++i;
    }
    const auto number = spanish ? parseSpokenNumberEs(words, i, 2) : parseSpokenNumber(words, i, 2);
    if (!number) {
        return invalid("mach: no value understood");
    }
    if (!onlyFillerFrom(words, i + number->words, spanish ? TRAILING_ES : TRAILING_EN)) {
        return notAnOrder();
    }
    std::string digits = number->digits;
    if (digits.size() == 1 && point) {
        digits += "0";  // "point eight" is .80
    }
    if (digits.size() != 2) {
        return invalid("mach: say the two digits after the point");
    }
    return order(AutoflightOrder::mach(std::stoi(digits)));
}

/** After "vertical speed": a sign, a value in feet per minute */
SpokenAutoflight parseVerticalSpeed(const Words& words, std::size_t from, bool spanish) {
    std::size_t i = from;
    int sign = 1;
    static const std::set<std::string> NEGATIVE_EN = {"minus", "negative", "descent", "descend"};
    static const std::set<std::string> POSITIVE_EN = {"plus", "positive", "climb"};
    static const std::set<std::string> NEGATIVE_ES = {"menos", "negativa", "negativo", "descenso"};
    static const std::set<std::string> POSITIVE_ES = {"mas", "positiva", "positivo", "ascenso"};
    if (i < words.size()) {
        if (contains(spanish ? NEGATIVE_ES : NEGATIVE_EN, words[i])) {
            sign = -1;
            ++i;
        } else if (contains(spanish ? POSITIVE_ES : POSITIVE_EN, words[i])) {
            ++i;
        }
    }
    const auto value = hundredsValue(words, i, spanish);
    if (!value) {
        return invalid("vertical speed: no value understood");
    }
    if (!onlyFillerFrom(words, i + value->second, spanish ? TRAILING_ES : TRAILING_EN)) {
        return notAnOrder();
    }
    return order(AutoflightOrder::verticalSpeed(sign * static_cast<int>(value->first)));
}

SpokenAutoflight parseHeadingValue(const Words& words, std::size_t from, bool spanish) {
    const auto number = spanish ? parseSpokenNumberEs(words, from, 3) : parseSpokenNumber(words, from, 3);
    if (!number) {
        return invalid("heading: no value understood");
    }
    if (!onlyFillerFrom(words, from + number->words, spanish ? TRAILING_ES : TRAILING_EN)) {
        return notAnOrder();
    }
    return order(AutoflightOrder::heading(static_cast<int>(number->value)));
}

SpokenAutoflight parseSpeedValue(const Words& words, std::size_t from, bool spanish) {
    const auto number = spanish ? parseSpokenNumberEs(words, from, 3) : parseSpokenNumber(words, from, 3);
    if (!number) {
        return invalid("speed: no value understood");
    }
    if (!onlyFillerFrom(words, from + number->words, spanish ? TRAILING_ES : TRAILING_EN)) {
        return notAnOrder();
    }
    return order(AutoflightOrder::speed(static_cast<int>(number->value)));
}

SpokenAutoflight parseAltitudeValue(const Words& words, std::size_t from, bool spanish) {
    const auto altitude = spanish ? parseSpokenAltitudeEs(words, from) : parseSpokenAltitude(words, from);
    if (!altitude) {
        return invalid("altitude: no value understood");
    }
    if (!onlyFillerFrom(words, from + altitude->words, spanish ? TRAILING_ES : TRAILING_EN)) {
        return notAnOrder();
    }
    return order(AutoflightOrder::altitude(static_cast<int>(altitude->feet), altitude->flightLevel));
}

// --- English ---------------------------------------------------------------------------------------------------------

SpokenAutoflight parseEnglish(Words words) {
    static const std::set<std::string> LEADING = {"set", "select", "turn", "left", "right", "fly", "please", "to",
                                                  "the", "captain", "now", "bug", "dial"};
    static const std::set<std::string> TAILING = {"please", "thanks", "now"};
    std::size_t first = 0;
    while (first < words.size() && contains(LEADING, words[first])) {
        ++first;
    }
    std::size_t last = words.size();
    while (last > first && contains(TAILING, words[last - 1])) {
        --last;
    }
    words = slice(words, first, last);
    if (words.empty()) {
        return notAnOrder();
    }
    if (const auto mode = modeOf(words)) {
        return modeOrder(*mode);
    }
    const std::string& head = words.front();
    if (head == "heading" || head == "hdg") {
        return parseHeadingValue(words, 1, false);
    }
    if (head == "altitude" || head == "alt") {
        return parseAltitudeValue(words, 1, false);
    }
    if (head == "flight" || head == "fl") {
        return parseAltitudeValue(words, 0, false);
    }
    if (head == "speed") {
        if (words.size() > 1 && words[1] == "mach") {
            return parseMach(words, 2, false);
        }
        return parseSpeedValue(words, 1, false);
    }
    if (head == "mach") {
        return parseMach(words, 1, false);
    }
    if (head == "vertical" && words.size() > 1 && words[1] == "speed") {
        return parseVerticalSpeed(words, 2, false);
    }
    if (head == "vs" || (head == "v" && words.size() > 1 && words[1] == "s")) {
        return parseVerticalSpeed(words, head == "vs" ? 1 : 2, false);
    }
    return notAnOrder();
}

// --- Spanish ---------------------------------------------------------------------------------------------------------

SpokenAutoflight parseSpanish(Words words) {
    static const std::set<std::string> LEADING = {"pon", "poner", "pone", "fija", "fijar", "fije", "selecciona",
                                                  "seleccionar", "ajusta", "ajustar", "gira", "gire", "girar", "vira",
                                                  "virar", "a", "la", "el", "los", "izquierda", "derecha", "por",
                                                  "favor", "capitan", "ahora", "al", "hacia"};
    static const std::set<std::string> TAILING = {"por", "favor", "gracias", "ya", "ahora"};
    std::size_t first = 0;
    while (first < words.size() && contains(LEADING, words[first])) {
        ++first;
    }
    std::size_t last = words.size();
    while (last > first + 1 && contains(TAILING, words[last - 1])) {
        --last;
    }
    words = slice(words, first, last);
    if (words.empty()) {
        return notAnOrder();
    }
    const std::string& head = words.front();
    if (head == "rumbo" || head == "rombo" || head == "proa") {
        return parseHeadingValue(words, 1, true);
    }
    if (head == "altitud" || head == "altura") {
        return parseAltitudeValue(words, 1, true);
    }
    if (head == "nivel" || head == "fl" || (head == "efe" && words.size() > 1 && words[1] == "ele")) {
        return parseAltitudeValue(words, 0, true);
    }
    if (head == "velocidad" || head == "velocidades") {
        if (words.size() > 1 && words[1] == "vertical") {
            return parseVerticalSpeed(words, 2, true);
        }
        if (words.size() > 1 && (words[1] == "mach" || words[1] == "mac")) {
            return parseMach(words, 2, true);
        }
        return parseSpeedValue(words, 1, true);
    }
    if (head == "mach" || head == "mac" || head == "mak") {
        return parseMach(words, 1, true);
    }
    return notAnOrder();
}

// --- the grammar -----------------------------------------------------------------------------------------------------

const std::array<const char*, 10> EN_DIGITS = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
const std::array<const char*, 10> ES_DIGITS = {"cero", "uno", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve"};

std::string digitWords(int value, int width, const std::array<const char*, 10>& names) {
    std::string digits = std::to_string(value);
    while (static_cast<int>(digits.size()) < width) {
        digits.insert(digits.begin(), '0');
    }
    std::string text;
    for (const char c : digits) {
        text += (text.empty() ? "" : " ") + std::string(names[static_cast<std::size_t>(c - '0')]);
    }
    return text;
}

/** 10..99 in English words: "ten", "fifteen", "twenty", "forty five" */
std::string enTwoDigits(int value) {
    static const std::array<const char*, 10> TEENS = {"ten",     "eleven",  "twelve",    "thirteen", "fourteen",
                                                      "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
    static const std::array<const char*, 10> TENS = {"",      "",      "twenty", "thirty", "forty",
                                                     "fifty", "sixty", "seventy", "eighty", "ninety"};
    if (value < 10) {
        return EN_DIGITS[static_cast<std::size_t>(value)];
    }
    if (value < 20) {
        return TEENS[static_cast<std::size_t>(value - 10)];
    }
    std::string text = TENS[static_cast<std::size_t>(value / 10)];
    if (value % 10 != 0) {
        text += std::string(" ") + EN_DIGITS[static_cast<std::size_t>(value % 10)];
    }
    return text;
}

/** 10..99 in Spanish words (with the accents of the model vocabulary): "diez", "quince", "veintidós", "cuarenta y cinco" */
std::string esTwoDigits(int value) {
    static const std::array<const char*, 20> BELOW_THIRTY = {
        "cero",      "uno",       "dos",       "tres",      "cuatro",     "cinco",       "seis",
        "siete",     "ocho",      "nueve",     "diez",      "once",       "doce",        "trece",
        "catorce",   "quince",    "dieciséis", "diecisiete", "dieciocho", "diecinueve"};
    static const std::array<const char*, 10> TENS = {"",        "",         "veinte",  "treinta", "cuarenta",
                                                     "cincuenta", "sesenta", "setenta", "ochenta", "noventa"};
    static const std::array<const char*, 10> TWENTIES = {"veinte",    "veintiuno",  "veintidós",  "veintitrés",
                                                         "veinticuatro", "veinticinco", "veintiséis", "veintisiete",
                                                         "veintiocho", "veintinueve"};
    if (value < 20) {
        return BELOW_THIRTY[static_cast<std::size_t>(value)];
    }
    if (value < 30) {
        return TWENTIES[static_cast<std::size_t>(value - 20)];
    }
    std::string text = TENS[static_cast<std::size_t>(value / 10)];
    if (value % 10 != 0) {
        text += std::string(" y ") + ES_DIGITS[static_cast<std::size_t>(value % 10)];
    }
    return text;
}

/** 100..900 in Spanish ("cien", "quinientos"); with a remainder 100 is "ciento" */
std::string esHundreds(int hundreds, bool remainder) {
    static const std::array<const char*, 10> NAMES = {"",           "cien",         "doscientos", "trescientos",
                                                      "cuatrocientos", "quinientos", "seiscientos", "setecientos",
                                                      "ochocientos", "novecientos"};
    if (hundreds == 1 && remainder) {
        return "ciento";
    }
    return NAMES[static_cast<std::size_t>(hundreds)];
}

void addAll(std::vector<std::string>& phrases, const std::vector<std::string>& prefixes, const std::vector<std::string>& forms,
            const std::string& infix = {}) {
    for (const auto& prefix : prefixes) {
        for (const auto& form : forms) {
            phrases.push_back(prefix + (infix.empty() ? "" : " " + infix) + " " + form);
        }
    }
}

// altitude, feet (multiples of 100 from 100 to 49000)

std::vector<std::string> enThousands(int thousands, bool natural) {
    // "five", "one zero", or with `natural` "ten", "forty five"
    return {natural && thousands >= 10 ? enTwoDigits(thousands) : digitWords(thousands, thousands >= 10 ? 2 : 1, EN_DIGITS)};
}

std::vector<std::string> enAltitudeForms(bool compact) {
    std::vector<std::string> forms;
    for (int feet = 100; feet <= domain::autoflight::MAX_ALTITUDE; feet += 100) {
        const int thousands = feet / 1000;
        const int hundreds = (feet % 1000) / 100;
        const std::string hundredsWord = hundreds > 0 ? std::string(EN_DIGITS[static_cast<std::size_t>(hundreds)]) + " hundred" : "";
        for (const bool natural : {false, true}) {
            if (natural && (compact || thousands < 10)) {
                continue;
            }
            std::string form;
            if (thousands == 0) {
                if (natural) {
                    continue;
                }
                form = hundredsWord;
            } else {
                form = enThousands(thousands, natural).front() + " thousand" + (hundreds > 0 ? " " + hundredsWord : "");
            }
            forms.push_back(form);
        }
    }
    return forms;
}

std::vector<std::string> enFlightLevelForms(bool compact) {
    std::vector<std::string> forms;
    for (int level = 10; level <= 490; level += 10) {
        forms.push_back(digitWords(level, 3, EN_DIGITS));
        if (compact) {
            continue;
        }
        const int hundreds = level / 100;
        const int rest = level % 100;
        if (hundreds > 0 && rest == 0) {
            forms.push_back(std::string(EN_DIGITS[static_cast<std::size_t>(hundreds)]) + " hundred");
        } else if (hundreds > 0) {
            forms.push_back(std::string(EN_DIGITS[static_cast<std::size_t>(hundreds)]) + " " + enTwoDigits(rest));
        } else {
            forms.push_back(enTwoDigits(rest));
        }
    }
    return forms;
}

std::vector<std::string> enHeadingForms() {
    std::vector<std::string> forms;
    for (int degrees = 0; degrees <= 360; ++degrees) {
        forms.push_back(digitWords(degrees, 3, EN_DIGITS));
    }
    return forms;
}

std::vector<std::string> enSpeedForms(bool compact) {
    std::vector<std::string> forms;
    for (int knots = domain::autoflight::MIN_SPEED; knots <= domain::autoflight::MAX_SPEED; ++knots) {
        forms.push_back(digitWords(knots, 3, EN_DIGITS));
        if (compact || knots % 10 != 0) {
            continue;
        }
        const int hundreds = knots / 100;
        forms.push_back(knots % 100 == 0 ? std::string(EN_DIGITS[static_cast<std::size_t>(hundreds)]) + " hundred"
                                         : std::string(EN_DIGITS[static_cast<std::size_t>(hundreds)]) + " " + enTwoDigits(knots % 100));
    }
    return forms;
}

std::vector<std::string> enMachForms() {
    std::vector<std::string> forms;
    for (int hundredths = domain::autoflight::MIN_MACH; hundredths <= domain::autoflight::MAX_MACH; ++hundredths) {
        forms.push_back("point " + digitWords(hundredths, 2, EN_DIGITS));
        if (hundredths % 10 == 0) {
            forms.push_back(std::string("point ") + EN_DIGITS[static_cast<std::size_t>(hundredths / 10)]);
        }
    }
    return forms;
}

std::vector<std::string> enVerticalSpeedForms(bool compact) {
    std::vector<std::string> forms;
    for (int rate = 100; rate <= domain::autoflight::MAX_VERTICAL_SPEED; rate += 100) {
        const int thousands = rate / 1000;
        const int hundreds = (rate % 1000) / 100;
        for (const char* sign : {"minus", "plus"}) {
            const std::string prefix = std::string(sign) + " ";
            if (thousands == 0) {
                forms.push_back(prefix + EN_DIGITS[static_cast<std::size_t>(hundreds)] + " hundred");
                continue;
            }
            const std::string base = std::string(EN_DIGITS[static_cast<std::size_t>(thousands)]) + " thousand";
            forms.push_back(prefix + base + (hundreds > 0 ? std::string(" ") + EN_DIGITS[static_cast<std::size_t>(hundreds)] + " hundred" : ""));
            if (compact || hundreds == 0) {
                continue;
            }
            forms.push_back(prefix + EN_DIGITS[static_cast<std::size_t>(thousands)] + " " + EN_DIGITS[static_cast<std::size_t>(hundreds)] + " hundred");
            if (thousands == 1) {
                forms.push_back(prefix + enTwoDigits(10 + hundreds) + " hundred");
            }
        }
    }
    for (const char* sign : {"minus", "plus"}) {
        forms.push_back(std::string(sign) + " zero");
    }
    return forms;
}

// Spanish

std::vector<std::string> esAltitudeForms(bool compact) {
    (void)compact;
    std::vector<std::string> forms;
    for (int feet = 100; feet <= domain::autoflight::MAX_ALTITUDE; feet += 100) {
        const int thousands = feet / 1000;
        const int hundreds = (feet % 1000) / 100;
        const std::string hundredsWord = hundreds > 0 ? esHundreds(hundreds, false) : "";
        if (thousands == 0) {
            forms.push_back(hundredsWord);
            continue;
        }
        const std::string tail = hundreds > 0 ? " " + hundredsWord : "";
        if (thousands == 1) {
            forms.push_back("mil" + tail);
            continue;
        }
        if (thousands < 10) {
            forms.push_back(digitWords(thousands, 1, ES_DIGITS) + " mil" + tail);
            continue;
        }
        forms.push_back(digitWords(thousands, 2, ES_DIGITS) + " mil" + tail);
        if (thousands % 10 != 1) {  // "veintiún mil" is spelled differently: only the digits for 21, 31, 41
            forms.push_back(esTwoDigits(thousands) + " mil" + tail);
        }
    }
    return forms;
}

std::vector<std::string> esFlightLevelForms(bool compact) {
    std::vector<std::string> forms;
    for (int level = 10; level <= 490; level += 10) {
        forms.push_back(digitWords(level, 3, ES_DIGITS));
        const int hundreds = level / 100;
        const int rest = level % 100;
        if (compact) {
            continue;
        }
        if (hundreds > 0) {
            forms.push_back(esHundreds(hundreds, rest != 0) + (rest != 0 ? " " + esTwoDigits(rest) : ""));
        } else {
            forms.push_back(esTwoDigits(rest));
        }
    }
    return forms;
}

std::vector<std::string> esSpeedForms(bool compact) {
    std::vector<std::string> forms;
    for (int knots = domain::autoflight::MIN_SPEED; knots <= domain::autoflight::MAX_SPEED; ++knots) {
        forms.push_back(digitWords(knots, 3, ES_DIGITS));
        if (compact || knots % 10 != 0) {
            continue;
        }
        const int hundreds = knots / 100;
        forms.push_back(esHundreds(hundreds, knots % 100 != 0) + (knots % 100 != 0 ? " " + esTwoDigits(knots % 100) : ""));
    }
    return forms;
}

std::vector<std::string> esMachForms() {
    std::vector<std::string> forms;
    for (int hundredths = domain::autoflight::MIN_MACH; hundredths <= domain::autoflight::MAX_MACH; ++hundredths) {
        forms.push_back("punto " + digitWords(hundredths, 2, ES_DIGITS));
        if (hundredths % 10 == 0) {
            forms.push_back(std::string("punto ") + ES_DIGITS[static_cast<std::size_t>(hundredths / 10)]);
        }
    }
    return forms;
}

std::vector<std::string> esVerticalSpeedForms() {
    std::vector<std::string> forms;
    for (int rate = 100; rate <= domain::autoflight::MAX_VERTICAL_SPEED; rate += 100) {
        const int thousands = rate / 1000;
        const int hundreds = (rate % 1000) / 100;
        for (const char* sign : {"menos", "más"}) {
            std::string text;
            if (thousands == 0) {
                text = esHundreds(hundreds, false);
            } else {
                text = thousands == 1 ? std::string("mil") : digitWords(thousands, 1, ES_DIGITS) + " mil";
                if (hundreds > 0) {
                    text += " " + esHundreds(hundreds, false);
                }
            }
            forms.push_back(std::string(sign) + " " + text);
        }
    }
    for (const char* sign : {"menos", "más"}) {
        forms.push_back(std::string(sign) + " cero");
    }
    return forms;
}

}  // namespace

SpokenAutoflight parseSpokenAutoflightOrder(std::string_view text, std::string_view language) {
    if (language == "es") {
        auto parsed = parseSpanish(spokenWordsEs(text));
        if (parsed.result != Result::NotAnOrder) {
            return parsed;
        }
        // the mode names are English, and the Spanish pilot may say the English forms of the values as well
    }
    return parseEnglish(spokenWords(text));
}

std::vector<std::string> autoflightModePhrases() {
    // only the names the recognizers hear: the words of the English model (not "lnav", "vnav", "autothrottle",
    // "autothrust", "localizer", "hdg", "appr", "lvl", "vor", "exped", "athr", which it does not know)
    return {"l nav",
            "el nav",
            "v nav",
            "vee nav",
            "level change",
            "heading select",
            "heading sel",
            "v s",
            "vertical speed",
            "vertical speed mode",
            "approach",
            "approach mode",
            "arm approach",
            "app",
            "loc",
            "v o r loc",
            "autopilot on",
            "autopilot engage",
            "engage autopilot",
            "autopilot off",
            "autopilot disengage",
            "disengage autopilot",
            "command a",
            "cmd a",
            "auto throttle on",
            "auto throttle off",
            "auto throttle arm",
            "arm auto throttle",
            "auto thrust on",
            "auto thrust off",
            "a t arm",
            "managed speed",
            "selected speed",
            "managed heading",
            "selected heading",
            "managed altitude",
            "push speed",
            "pull speed",
            "push heading",
            "pull heading",
            "push altitude",
            "pull altitude",
            "open climb",
            "open descent",
            "expedite",
            "autopilot one on",
            "autopilot one off",
            "autopilot two on",
            "autopilot two off"};
}

std::vector<std::string> autoflightOrderPhrases(std::string_view language, bool compact) {
    std::vector<std::string> phrases;
    if (language == "es") {
        const std::vector<std::string> heading = compact ? std::vector<std::string>{"rumbo"} : std::vector<std::string>{"rumbo", "pon rumbo"};
        const std::vector<std::string> altitude = compact ? std::vector<std::string>{"altitud"} : std::vector<std::string>{"altitud", "pon altitud"};
        const std::vector<std::string> level = compact ? std::vector<std::string>{"nivel de vuelo"} : std::vector<std::string>{"nivel de vuelo", "pon nivel de vuelo"};
        const std::vector<std::string> speed = compact ? std::vector<std::string>{"velocidad"} : std::vector<std::string>{"velocidad", "pon velocidad"};
        const std::vector<std::string> mach = compact ? std::vector<std::string>{"mach"} : std::vector<std::string>{"mach", "pon mach"};
        const std::vector<std::string> vertical = compact ? std::vector<std::string>{"velocidad vertical"} : std::vector<std::string>{"velocidad vertical", "pon velocidad vertical"};
        std::vector<std::string> headingForms;
        for (int degrees = 0; degrees <= 360; ++degrees) {
            headingForms.push_back(digitWords(degrees, 3, ES_DIGITS));
        }
        addAll(phrases, heading, headingForms);
        addAll(phrases, altitude, esAltitudeForms(compact));
        addAll(phrases, level, esFlightLevelForms(compact));
        addAll(phrases, speed, esSpeedForms(compact));
        addAll(phrases, mach, esMachForms());
        addAll(phrases, vertical, esVerticalSpeedForms());
    } else {
        const std::vector<std::string> heading = compact ? std::vector<std::string>{"heading"}
                                                         : std::vector<std::string>{"heading", "set heading", "turn left heading", "turn right heading"};
        const std::vector<std::string> altitude = compact ? std::vector<std::string>{"altitude"} : std::vector<std::string>{"altitude", "set altitude"};
        const std::vector<std::string> level = compact ? std::vector<std::string>{"flight level"} : std::vector<std::string>{"flight level", "set flight level"};
        const std::vector<std::string> speed = compact ? std::vector<std::string>{"speed"} : std::vector<std::string>{"speed", "set speed"};
        const std::vector<std::string> mach = compact ? std::vector<std::string>{"mach"} : std::vector<std::string>{"mach", "set mach"};
        const std::vector<std::string> vertical = compact ? std::vector<std::string>{"vertical speed"} : std::vector<std::string>{"vertical speed", "set vertical speed"};
        addAll(phrases, heading, enHeadingForms());
        addAll(phrases, altitude, enAltitudeForms(compact));
        addAll(phrases, level, enFlightLevelForms(compact));
        addAll(phrases, speed, enSpeedForms(compact));
        addAll(phrases, mach, enMachForms());
        addAll(phrases, vertical, enVerticalSpeedForms(compact));
    }
    std::vector<std::string> normalized;
    normalized.reserve(phrases.size());
    std::set<std::string> seen;
    for (const auto& phrase : phrases) {
        auto text = normalizeSpeech(phrase);
        if (seen.insert(text).second) {
            normalized.push_back(std::move(text));
        }
    }
    return normalized;
}

}  // namespace vc::app
