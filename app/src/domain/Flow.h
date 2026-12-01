#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Procedure.h"

namespace vc::domain {

/** One item of a flow as listed in the SOP, e.g. "TRANSPONDER ... TA/RA" */
struct FlowItem {
    /** SOP item, shown in the UI */
    std::string item;
    /** Time the crew member needs to reach and execute the item, in milliseconds */
    int durationMs = 2000;
    /** The item is only executed when this returns true (default: always) */
    Condition condition;
    /** Actions on the aircraft, computed when the item is executed. None for the items which are only verified. */
    std::function<CockpitActions(const VariableReader&)> actions;
    /** Phrases said when the item is executed, e.g. an announcement to the cabin */
    Utterances speech;
    /**
     * Actions emitted on every update while the item is being performed (its time has not elapsed yet), e.g. to keep
     * a spring-loaded test switch pushed. The item condition is evaluated once when the item starts; when false
     * nothing is held. The `actions` are still executed at the end of the item.
     */
    std::function<CockpitActions(const VariableReader&)> holdActions;
};

/** A sequence of SOP items performed by the pilot monitoring at a human pace, e.g. the after start flow */
struct Flow {
    std::string id;
    /** Shown in the UI, e.g. "Before takeoff flow" */
    std::string name;
    std::vector<FlowItem> items;
};

/** An item which is only verified: it takes the time of the crew member but has no action */
inline FlowItem verify(std::string item, int durationMs = 2500) {
    return FlowItem{std::move(item), durationMs, {}, {}, {}};
}

}  // namespace vc::domain
