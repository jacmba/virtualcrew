#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Procedure.h"

namespace vc::domain {

/** Who responds to a checklist item, as written in the checklist (e.g. Boeing: PF, PM, C, F/O, Both) */
enum class Responder { PilotFlying, PilotMonitoring, Captain, FirstOfficer, Both };

/** An item of a normal checklist: challenge read by the pilot monitoring, response by the responder */
struct ChecklistItem {
    /** As written in the checklist, shown in the UI, e.g. "Flaps ... __, green light" */
    std::string name;
    /** Challenge read by the pilot monitoring */
    PhraseId challenge;
    Responder responder = Responder::PilotFlying;
    /** Response, may be composed from the state of the aircraft, e.g. {"flapsFive", "greenLight"} */
    std::function<std::vector<PhraseId>(const VariableReader&)> response;
    /** Verification by the pilot monitoring looking at the cockpit. The item is accepted if not defined. */
    Condition verify;
};

/** A normal checklist */
struct Checklist {
    std::string id;
    /** Shown in the UI, e.g. "BEFORE START" */
    std::string name;
    /** Request of the pilot flying, e.g. "Before start checklist" */
    PhraseId request;
    /** Announcement of the pilot monitoring when completed, e.g. "Before start checklist complete" */
    PhraseId complete;
    std::vector<ChecklistItem> items;
};

/** A fixed response, e.g. "Set" */
inline std::function<std::vector<PhraseId>(const VariableReader&)> respond(PhraseId phrase) {
    return [phrase = std::move(phrase)](const VariableReader&) { return std::vector<PhraseId>{phrase}; };
}

}  // namespace vc::domain
