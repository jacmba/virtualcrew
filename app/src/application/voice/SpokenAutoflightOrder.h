#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "domain/Autoflight.h"

namespace vc::app {

/** What the captain's words are as an autoflight order (FCU/MCP) */
struct SpokenAutoflight {
    enum class Result {
        /** Not an order of the panel */
        NotAnOrder,
        /** An order, complete */
        Order,
        /** An order of the panel whose value is missing, not understood or out of range: `reason` says why */
        Invalid,
    };

    Result result = Result::NotAnOrder;
    domain::AutoflightOrder order;
    std::string reason;
};

/**
 * Understands what the captain said as an order for the FCU or the MCP, in the language of the voice ("en", "es"): the
 * Spanish voice understands the Spanish forms and the English ones (the mode names are English in both).
 *
 *   Altitude:  "set altitude five thousand", "altitude one zero thousand", "altitude five thousand five hundred",
 *              "flight level one two zero" / "altitud cinco mil", "nivel de vuelo uno dos cero"
 *   Heading:   "heading two seven zero", "turn left heading two seven zero", "heading two hundred seventy" / "rumbo dos
 *              siete cero"
 *   Speed:     "speed two five zero", "speed two fifty" / "velocidad dos cinco cero"
 *   Mach:      "mach point seven eight" / "mach punto siete ocho"
 *   V/S:       "vertical speed minus one thousand", "vertical speed plus one five hundred" / "velocidad vertical menos mil"
 *   Modes:     "L nav", "V nav", "level change", "heading select", "V S", "approach", "localizer", "autopilot on",
 *              "autothrottle arm", "managed speed", "selected heading", "open climb", "expedite", "autopilot one off" ...
 *
 * The usual manglings are understood ("niner", "oh", "lvl chg", "el nav", "rombo", "mac punto"); anything else the
 * recognizer string together that is not an order is NotAnOrder, an order with a value that does not fit is Invalid.
 */
[[nodiscard]] SpokenAutoflight parseSpokenAutoflightOrder(std::string_view text, std::string_view language);

/**
 * The phrases the recognizer is asked to listen for to hear the orders of a language (normalized text, as the grammar of
 * the models wants it), every value of every order in the forms a pilot says it. `compact`: one form and one verb per
 * order (the English forms for the Spanish voice, whose English model has to listen for the modes anyway).
 */
[[nodiscard]] std::vector<std::string> autoflightOrderPhrases(std::string_view language, bool compact = false);

/** The mode phrases only (always English: the names of the modes of the FMA) */
[[nodiscard]] std::vector<std::string> autoflightModePhrases();

}  // namespace vc::app
