#pragma once

#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "Utterance.h"
#include "VariableReader.h"

namespace vc::domain {

using Condition = std::function<bool(const VariableReader&)>;

/** A callout made by the pilot monitoring as soon as its condition is met, e.g. "Eighty knots" */
struct CalloutStep {
    std::string id;
    /** The callout is made when this returns true */
    Condition when;
    /** The callout is not made at all (missing data, the moment has passed) when this returns true */
    Condition skip;
    PhraseId phrase;
    /** Reply of the pilot flying, e.g. "Checked" to "Eighty knots" */
    std::optional<PhraseId> reply;
};

/** An order given by the pilot flying with the primary button, executed and confirmed by the pilot monitoring */
struct OrderStep {
    std::string id;
    /** The order can be given when this returns true */
    Condition available;
    /** The order is not needed anymore, e.g. the pilot flying did it manually */
    Condition done;
    /** Phrase of the pilot flying */
    PhraseId order;
    /** Confirmation of the pilot monitoring, may depend on the aircraft (e.g. the new flaps position) */
    std::function<std::optional<PhraseId>(const VariableReader&)> confirmation;
    /** Answer of the pilot monitoring when the order is not possible yet, e.g. "check speed" */
    std::optional<PhraseId> unavailablePhrase;
    /** Actions of the pilot monitoring, executed with the confirmation */
    std::function<CockpitActions(const VariableReader&)> actions;
};

using ProcedureStep = std::variant<CalloutStep, OrderStep>;

/** A part of the SOP executed step by step in order: takeoff, approach, go-around */
struct Procedure {
    std::string id;
    std::vector<ProcedureStep> steps;

    /** Abort with the secondary button, e.g. a rejected takeoff */
    struct Abort {
        std::function<bool(const VariableReader&, std::size_t stepIndex)> available;
        /** Phrase of the pilot flying, e.g. "Stop" */
        PhraseId order;
        std::function<CockpitActions(const VariableReader&)> actions;
    };
    std::optional<Abort> abort;

    /** The procedure is skipped when this returns true before its first step, e.g. a takeoff when airborne */
    Condition notApplicable;
    /** The procedure starts again when this returns true after it was completed or aborted */
    Condition reset;
};

}  // namespace vc::domain
