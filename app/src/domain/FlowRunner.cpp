#include "FlowRunner.h"

#include <algorithm>

namespace vc::domain {

void FlowRunner::start(Flow flow, TimeMs now) {
    if (current_) {
        queue_.push_back(std::move(flow));
    } else {
        begin(std::move(flow), now);
    }
}

void FlowRunner::cancel() {
    queue_.clear();
    current_.reset();
}

CrewOutput FlowRunner::update(TimeMs now, const VariableReader& aircraft) {
    CrewOutput output;

    while (current_ && now >= nextItemAt_) {
        if (itemIndex_ < current_->items.size()) {
            const auto& item = current_->items[itemIndex_];
            if (!item.condition || item.condition(aircraft)) {
                if (item.actions) {
                    output.act(item.actions(aircraft));
                }
                for (const auto& utterance : item.speech) {
                    output.say(utterance);
                }
            }
        }

        ++itemIndex_;
        holdEvaluated_ = false;
        if (itemIndex_ >= current_->items.size()) {
            // the next flow starts when this one is finished
            if (queue_.empty()) {
                current_.reset();
            } else {
                Flow next = std::move(queue_.front());
                queue_.pop_front();
                begin(std::move(next), nextItemAt_);
            }
        } else {
            nextItemAt_ += current_->items[itemIndex_].durationMs;
        }
    }

    // the crew member is holding the current item: repeat its hold actions until its time has elapsed
    if (current_ && itemIndex_ < current_->items.size()) {
        const auto& item = current_->items[itemIndex_];
        if (item.holdActions) {
            if (!holdEvaluated_) {
                holdActive_ = !item.condition || item.condition(aircraft);
                holdEvaluated_ = true;
            }
            if (holdActive_) {
                output.act(item.holdActions(aircraft));
            }
        }
    }

    return output;
}

bool FlowRunner::isPendingOrRunning(const std::string& id) const {
    return (current_ && current_->id == id) ||
           std::any_of(queue_.begin(), queue_.end(), [&id](const Flow& flow) { return flow.id == id; });
}

std::optional<std::string> FlowRunner::currentFlowId() const {
    return current_ ? std::optional(current_->id) : std::nullopt;
}

std::optional<std::string> FlowRunner::currentItem() const {
    if (!current_ || itemIndex_ >= current_->items.size()) {
        return std::nullopt;
    }
    return current_->items[itemIndex_].item;
}

void FlowRunner::begin(Flow flow, TimeMs startTime) {
    current_ = std::move(flow);
    itemIndex_ = 0;
    holdEvaluated_ = false;
    nextItemAt_ = startTime + (current_->items.empty() ? 0 : current_->items.front().durationMs);
}

}  // namespace vc::domain
