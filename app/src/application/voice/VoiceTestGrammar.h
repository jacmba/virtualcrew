#pragma once

#include <string>
#include <vector>

namespace vc::app {

/** Words that are always understood, whatever the crew is doing: they have no action yet (tests of the recognizer) */
inline const std::vector<std::string>& globalVoicePhrases() {
    static const std::vector<std::string> phrases = {"say again", "stand by"};
    return phrases;
}

/**
 * Fixed grammar of typical SOP phrases to try the recognizer with your own voice (`virtualcrew-testbench --listen`):
 * ids of the phrase catalogue (voices/<lang>/phrases.json, their text is the phrase) and a few texts of their own.
 */
inline const std::vector<std::string>& testGrammarPhraseIds() {
    static const std::vector<std::string> ids = {
        "beforeStartChecklist", "beforeTaxiChecklist", "beforeTakeoffChecklist", "afterTakeoffChecklist",
        "descentChecklist",     "approachChecklist",   "landingChecklist",       "shutdownChecklist",
        "secureChecklist",      "gearUp",              "flapsOne",               "flapsFive",
        "flapsFifteen",         "flapsThirty",         "flapsForty",             "flapsUp",
        "startEngineOne",       "startEngineTwo",      "clearLeft",              "respSet",
        "respChecked",          "respClosedAndLocked", "respOn",                 "respOff",
        "respAuto",             "respCutoff",          "flightControlCheck",     "taxiLightsOff",
        "reject",
    };
    return ids;
}

/** Texts added to the test grammar next to the phrases of the catalogue */
inline const std::vector<std::string>& testGrammarExtraPhrases() {
    static const std::vector<std::string> phrases = {"gear down", "line up"};
    return phrases;
}

}  // namespace vc::app
