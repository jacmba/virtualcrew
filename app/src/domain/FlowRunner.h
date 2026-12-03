#pragma once

#include <deque>
#include <optional>
#include <string>

#include "ActionPlan.h"
#include "Flow.h"

namespace vc::domain {

/**
 * Performs the flows one after the other. A flow starts after a reaction delay; each item starts when the previous one
 * is over and nobody is speaking, performs its gestures at its start, and lasts its duration.
 */
class FlowRunner {
public:
    /** Reaction time of the crew member between the trigger of a flow and its first item, 1.5 to 3 s, deterministic */
    static int reactionDelayMs(const std::string& flowId);

    /** Starts the flow, or queues it after the flow being performed */
    void start(Flow flow, TimeMs now);
    void cancel();

    /**
     * `speaking`: somebody speaks or is about to (the speech queue is not empty): no item starts meanwhile, the crew
     * member does not act while someone talks.
     */
    CrewOutput update(TimeMs now, const VariableReader& aircraft, bool speaking = false);

    [[nodiscard]] bool busy() const { return current_.has_value(); }
    [[nodiscard]] bool isPendingOrRunning(const std::string& id) const;
    [[nodiscard]] std::optional<std::string> currentFlowId() const;
    [[nodiscard]] std::optional<std::string> currentFlowName() const {
        return current_ ? std::optional(current_->name) : std::nullopt;
    }
    /** The item being performed or about to be, for the UI */
    [[nodiscard]] std::optional<std::string> currentItem() const;

private:
    void begin(Flow flow, TimeMs triggerTime);
    void startItem(TimeMs start, const VariableReader& aircraft, CrewOutput& output);
    void endItem(const VariableReader& aircraft, CrewOutput& output);

    std::optional<Flow> current_;
    std::deque<Flow> queue_;
    std::size_t itemIndex_ = 0;
    /** The item is being performed (started, not over) */
    bool itemActive_ = false;
    /** The next item may start from this time */
    TimeMs readyAt_ = 0;
    /** A start was delayed because somebody was speaking: the item starts when the speech is over, not before */
    bool delayed_ = false;
    TimeMs itemEndAt_ = 0;
    /** Whether the item condition held at its start */
    bool itemPerformed_ = false;
    ActionPlan plan_;
};

}  // namespace vc::domain
