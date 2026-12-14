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
    /** Gestures of the pilot monitoring, starting with the confirmation */
    std::function<Gestures(const VariableReader&)> actions;
    /**
     * Said by the pilot monitoring before the confirmation, e.g. "speed check" before "flaps one" (the Fenix): the
     * gestures start with the confirmation, after it
     */
    std::optional<PhraseId> confirmationPrefix;
    /**
     * The phrase of the pilot flying when it depends on the aircraft ("flaps fifteen" once the gear is down already
     * instead of "gear down, flaps fifteen"); empty: `order`
     */
    std::function<PhraseId(const VariableReader&)> orderFor;
    /**
     * Voice recognition: the orders of a lane (e.g. "flaps", "gear") stay in sequence among themselves, but an order of
     * another lane may be given before the pending ones: the gear down before the next flaps. An empty lane: only in
     * sequence.
     */
    std::string lane;
};

using ProcedureStep = std::variant<CalloutStep, OrderStep>;

/** A part of the SOP executed step by step in order: takeoff, approach, go-around */
struct Procedure {
    std::string id;
    std::vector<ProcedureStep> steps;
    /**
     * Orders that are not a step of the sequence and can be given whenever they are possible and not done (voice
     * recognition, e.g. "gear down" at any time of the approach); they are never offered by the primary button
     */
    std::vector<OrderStep> extraOrders;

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
