#include "ProcedureRunner.h"

#include <algorithm>

namespace vc::domain {

namespace {

bool holds(const Condition& condition, const VariableReader& aircraft) {
    return condition && condition(aircraft);
}

PhraseId phraseOf(const OrderStep& order, const VariableReader& aircraft) {
    return order.orderFor ? order.orderFor(aircraft) : order.order;
}

}  // namespace

ProcedureRunner::ProcedureRunner(Procedure procedure) : procedure_(std::move(procedure)) {
    if (procedure_.steps.empty()) {
        state_ = ProcedureState::Completed;
    }
}

CrewOutput ProcedureRunner::update(const VariableReader& aircraft) {
    CrewOutput output;

    if (state_ != ProcedureState::Running) {
        if (holds(procedure_.reset, aircraft)) {
            reset();
        }
        return output;
    }

    if (stepIndex_ == 0 && holds(procedure_.notApplicable, aircraft)) {
        state_ = ProcedureState::Completed;
        return output;
    }

    forgetStaleWaitingOrder(aircraft);

    while (state_ == ProcedureState::Running) {
        const auto& step = procedure_.steps[stepIndex_];
        if (const auto* callout = std::get_if<CalloutStep>(&step)) {
            if (holds(callout->skip, aircraft)) {
                advance();
            } else if (holds(callout->when, aircraft)) {
                output.say(Utterance::pm(callout->phrase));
                if (callout->reply) {
                    output.say(Utterance::pf(*callout->reply));
                }
                advance();
            } else {
                break;
            }
        } else if (holds(std::get<OrderStep>(step).done, aircraft)) {
            advance();
        } else {
            break;
        }
    }

    return output;
}

CrewOutput ProcedureRunner::input(CrewInput input, const VariableReader& aircraft) {
    CrewOutput output;
    if (state_ != ProcedureState::Running) {
        return output;
    }

    if (input == CrewInput::Primary) {
        const auto index = nextOrderIndex();
        if (!index) {
            return output;
        }
        const auto& order = std::get<OrderStep>(procedure_.steps[*index]);
        if (!order.available || order.available(aircraft)) {
            stepIndex_ = *index;
            executeOrder(order, aircraft, output);
            advance();
        } else if (order.unavailablePhrase && waitingOrder_ != order.id) {
            // answered once: the pilot flying gives the order again when it becomes possible
            output.say(Utterance::pf(phraseOf(order, aircraft)));
            output.say(Utterance::pm(*order.unavailablePhrase));
            waitingOrder_ = order.id;
        }
        return output;
    }

    if (procedure_.abort && procedure_.abort->available && procedure_.abort->available(aircraft, stepIndex_)) {
        auto utterance = Utterance::pf(procedure_.abort->order);
        if (procedure_.abort->actions) {
            utterance.actions = oneGesture(procedure_.abort->actions(aircraft));
        }
        output.say(std::move(utterance));
        state_ = ProcedureState::Aborted;
    } else if (std::holds_alternative<OrderStep>(procedure_.steps[stepIndex_])) {
        // the pilot flying skips the pending order
        advance();
    }
    return output;
}

std::optional<std::string> ProcedureRunner::nextOrderId() const {
    if (state_ != ProcedureState::Running) {
        return std::nullopt;
    }
    const auto index = nextOrderIndex();
    if (!index) {
        return std::nullopt;
    }
    return std::get<OrderStep>(procedure_.steps[*index]).id;
}

std::optional<PhraseId> ProcedureRunner::nextOrderPhrase(const VariableReader& aircraft) const {
    const auto index = state_ == ProcedureState::Running ? nextOrderIndex() : std::nullopt;
    if (!index) {
        return std::nullopt;
    }
    return phraseOf(std::get<OrderStep>(procedure_.steps[*index]), aircraft);
}

std::vector<ProcedureRunner::FreeOrder> ProcedureRunner::freeOrders(const VariableReader& aircraft) const {
    std::vector<FreeOrder> orders;
    if (state_ != ProcedureState::Running) {
        return orders;
    }
    const auto possible = [&aircraft](const OrderStep& order) {
        return !holds(order.done, aircraft) && (!order.available || order.available(aircraft) || order.unavailablePhrase);
    };
    // the orders still to give before: a lane waits for the pending orders of its own (and an order without lane for all)
    std::vector<const OrderStep*> pending;
    for (std::size_t i = stepIndex_; i < procedure_.steps.size(); ++i) {
        const auto* order = std::get_if<OrderStep>(&procedure_.steps[i]);
        if (order == nullptr || holds(order->done, aircraft)) {
            continue;
        }
        const bool blocked = std::any_of(pending.begin(), pending.end(), [order](const OrderStep* before) {
            return before->lane.empty() || order->lane.empty() || before->lane == order->lane;
        });
        pending.push_back(order);
        if (!blocked && possible(*order)) {
            orders.push_back({order->id, phraseOf(*order, aircraft)});
        }
    }
    for (const auto& extra : procedure_.extraOrders) {
        if (possible(extra)) {
            orders.push_back({extra.id, phraseOf(extra, aircraft)});
        }
    }
    return orders;
}

CrewOutput ProcedureRunner::giveFreeOrder(const std::string& id, const VariableReader& aircraft) {
    CrewOutput output;
    const auto offered = freeOrders(aircraft);
    if (std::none_of(offered.begin(), offered.end(), [&id](const FreeOrder& order) { return order.id == id; })) {
        return output;
    }
    const OrderStep* order = nullptr;
    for (std::size_t i = stepIndex_; i < procedure_.steps.size() && order == nullptr; ++i) {
        if (const auto* step = std::get_if<OrderStep>(&procedure_.steps[i]); step != nullptr && step->id == id) {
            order = step;
            if (i == stepIndex_) {
                // the order of the primary button: not given twice before the aircraft shows it
                if (!order->available || order->available(aircraft)) {
                    executeOrder(*order, aircraft, output);
                    advance();
                    return output;
                }
            }
        }
    }
    for (const auto& extra : procedure_.extraOrders) {
        if (order == nullptr && extra.id == id) {
            order = &extra;
        }
    }
    if (order == nullptr) {
        return output;
    }
    if (!order->available || order->available(aircraft)) {
        executeOrder(*order, aircraft, output);
    } else if (order->unavailablePhrase) {
        output.say(Utterance::pf(phraseOf(*order, aircraft)));
        output.say(Utterance::pm(*order->unavailablePhrase));
    }
    return output;
}

CrewOutput ProcedureRunner::giveCurrentOrder(const VariableReader& aircraft) {
    CrewOutput output;
    if (state_ != ProcedureState::Running || stepIndex_ >= procedure_.steps.size()) {
        return output;
    }
    const auto* order = std::get_if<OrderStep>(&procedure_.steps[stepIndex_]);
    if (order == nullptr || holds(order->done, aircraft) || (order->available && !order->available(aircraft))) {
        return output;
    }
    executeOrder(*order, aircraft, output);
    advance();
    return output;
}

bool ProcedureRunner::nextOrderAvailable(const VariableReader& aircraft) const {
    const auto index = state_ == ProcedureState::Running ? nextOrderIndex() : std::nullopt;
    if (!index) {
        return false;
    }
    const auto& order = std::get<OrderStep>(procedure_.steps[*index]);
    return !order.available || order.available(aircraft);
}

std::optional<std::string> ProcedureRunner::currentStepId() const {
    if (state_ != ProcedureState::Running) {
        return std::nullopt;
    }
    return std::visit([](const auto& step) { return step.id; }, procedure_.steps[stepIndex_]);
}

void ProcedureRunner::reset() {
    stepIndex_ = 0;
    waitingOrder_.reset();
    state_ = procedure_.steps.empty() ? ProcedureState::Completed : ProcedureState::Running;
}

std::optional<std::size_t> ProcedureRunner::nextOrderIndex() const {
    for (std::size_t i = stepIndex_; i < procedure_.steps.size(); ++i) {
        if (std::holds_alternative<OrderStep>(procedure_.steps[i])) {
            return i;
        }
    }
    return std::nullopt;
}

void ProcedureRunner::forgetStaleWaitingOrder(const VariableReader& aircraft) {
    if (!waitingOrder_) {
        return;
    }
    const auto index = nextOrderIndex();
    const auto* order = index ? &std::get<OrderStep>(procedure_.steps[*index]) : nullptr;
    if (order == nullptr || order->id != *waitingOrder_ || holds(order->done, aircraft)) {
        waitingOrder_.reset();  // the order changed or was done manually
    }
}

void ProcedureRunner::executeOrder(const OrderStep& order, const VariableReader& aircraft, CrewOutput& output) const {
    output.say(Utterance::pf(phraseOf(order, aircraft)));
    Gestures actions = order.actions ? order.actions(aircraft) : Gestures{};
    const auto confirmation = order.confirmation ? order.confirmation(aircraft) : std::nullopt;
    if (confirmation) {
        if (order.confirmationPrefix) {
            output.say(Utterance::pm(*order.confirmationPrefix));
        }
        // the pilot monitoring acts while confirming
        output.say(Utterance::pm(*confirmation).withActions(std::move(actions)));
    } else {
        output.act(flatten(actions));
    }
}

void ProcedureRunner::advance() {
    waitingOrder_.reset();
    ++stepIndex_;
    if (stepIndex_ >= procedure_.steps.size()) {
        state_ = ProcedureState::Completed;
    }
}

}  // namespace vc::domain
