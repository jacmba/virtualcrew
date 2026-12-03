#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Procedure.h"

namespace vc::domain {

/**
 * One item of a flow as listed in the SOP, e.g. "TRANSPONDER ... TA/RA". The crew member performs it at the start of the
 * item (its gestures one after the other, a human pause between them), then the rest of the duration is the pause
 * before the next item.
 */
struct FlowItem {
    /** SOP item, shown in the UI */
    std::string item;
    /**
     * Time the item takes, in milliseconds: at least the time its gestures need. An item which is only verified (or
     * skipped because its condition is false) takes this time too.
     */
    int durationMs = 2000;
    /** The item is only performed when this returns true, evaluated when it starts (default: always) */
    Condition condition;
    /** Gestures on the aircraft, computed when the item starts. None for the items which are only verified. */
    std::function<Gestures(const VariableReader&)> actions;
    /** Phrases said when the item starts, e.g. an announcement to the cabin */
    Utterances speech;
    /**
     * Actions emitted on every update while the item is being performed (its time has not elapsed yet), e.g. to keep
     * a spring-loaded test switch pushed. The item condition is evaluated once when the item starts; when false
     * nothing is held.
     */
    std::function<CockpitActions(const VariableReader&)> holdActions;
    /** Actions executed at the end of the item, e.g. the release of the held switch (if the condition still holds) */
    std::function<CockpitActions(const VariableReader&)> release;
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
    return FlowItem{std::move(item), durationMs, {}, {}, {}, {}, {}};
}

}  // namespace vc::domain
