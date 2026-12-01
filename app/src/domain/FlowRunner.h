#pragma once

#include <deque>
#include <optional>
#include <string>

#include "Flow.h"

namespace vc::domain {

/** Performs the flows one after the other, each item after its duration */
class FlowRunner {
public:
    /** Starts the flow, or queues it after the flow being performed */
    void start(Flow flow, TimeMs now);
    void cancel();

    CrewOutput update(TimeMs now, const VariableReader& aircraft);

    [[nodiscard]] bool busy() const { return current_.has_value(); }
    [[nodiscard]] bool isPendingOrRunning(const std::string& id) const;
    [[nodiscard]] std::optional<std::string> currentFlowId() const;
    [[nodiscard]] std::optional<std::string> currentFlowName() const {
        return current_ ? std::optional(current_->name) : std::nullopt;
    }
    /** The item being performed, for the UI */
    [[nodiscard]] std::optional<std::string> currentItem() const;

private:
    void begin(Flow flow, TimeMs startTime);

    std::optional<Flow> current_;
    std::deque<Flow> queue_;
    std::size_t itemIndex_ = 0;
    TimeMs nextItemAt_ = 0;
    /** Whether the condition of the current item has been evaluated for its hold actions, and its result */
    bool holdEvaluated_ = false;
    bool holdActive_ = false;
};

}  // namespace vc::domain
