#include "FlowRunner.h"

#include <algorithm>

namespace vc::domain {

int FlowRunner::reactionDelayMs(const std::string& flowId) {
    return 1500 + 100 * static_cast<int>(hashed(seedOf(flowId), 0) % 16);
}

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
    itemActive_ = false;
    plan_.clear();
}

CrewOutput FlowRunner::update(TimeMs now, const VariableReader& aircraft, bool speaking) {
    CrewOutput output;

    while (current_) {
        if (!itemActive_) {
            if (itemIndex_ >= current_->items.size()) {
                // the next flow starts after its reaction delay, when this one is finished
                const TimeMs finished = readyAt_;
                if (queue_.empty()) {
                    current_.reset();
                } else {
                    Flow next = std::move(queue_.front());
                    queue_.pop_front();
                    begin(std::move(next), finished);
                }
                continue;
            }
            if (now < readyAt_) {
                break;
            }
            if (speaking) {
                delayed_ = true;
                break;
            }
            if (delayed_) {
                // the crew member was busy (speaking, performing an order): a human pause before going on
                delayed_ = false;
                readyAt_ = now + humanPauseMs(static_cast<std::uint32_t>(itemIndex_), static_cast<std::uint32_t>(now));
                if (now < readyAt_) {
                    break;
                }
            }
            startItem(readyAt_, aircraft, output);
            // the speech of the item has not started yet: nothing else starts in the meantime
            speaking = speaking || !current_->items[itemIndex_].speech.empty();
        }

        output.act(plan_.takeDue(now));
        if (now < itemEndAt_) {
            break;
        }
        endItem(aircraft, output);
    }

    // the crew member is holding the current item: repeat its hold actions until its time has elapsed
    if (current_ && itemActive_ && itemPerformed_) {
        const auto& item = current_->items[itemIndex_];
        if (item.holdActions) {
            output.act(item.holdActions(aircraft));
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

void FlowRunner::begin(Flow flow, TimeMs triggerTime) {
    current_ = std::move(flow);
    itemIndex_ = 0;
    itemActive_ = false;
    delayed_ = false;
    plan_.clear();
    readyAt_ = triggerTime + reactionDelayMs(current_->id);
}

void FlowRunner::startItem(TimeMs start, const VariableReader& aircraft, CrewOutput& output) {
    const auto& item = current_->items[itemIndex_];
    itemActive_ = true;
    itemPerformed_ = !item.condition || item.condition(aircraft);
    itemEndAt_ = start + item.durationMs;
    plan_.clear();
    if (!itemPerformed_) {
        return;
    }
    for (const auto& utterance : item.speech) {
        output.say(utterance);
    }
    if (item.actions) {
        const auto seed = seedOf(current_->id) + static_cast<std::uint32_t>(itemIndex_);
        plan_ = ActionPlan::of(item.actions(aircraft), start, seed);
        // the item lasts at least as long as its gestures, plus the pause before the next one
        if (!plan_.empty()) {
            itemEndAt_ = std::max(itemEndAt_, plan_.end() + humanPauseMs(seed, 0xFFFF));
        }
    }
}

void FlowRunner::endItem(const VariableReader& aircraft, CrewOutput& output) {
    const auto& item = current_->items[itemIndex_];
    itemActive_ = false;
    readyAt_ = itemEndAt_;
    if (item.release && (!item.condition || item.condition(aircraft))) {
        output.act(item.release(aircraft));
        // releasing the switch is a gesture too: the next item does not start at once
        readyAt_ += humanPauseMs(seedOf(current_->id), static_cast<std::uint32_t>(itemIndex_));
    }
    ++itemIndex_;
}

}  // namespace vc::domain
