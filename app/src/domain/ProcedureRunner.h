#pragma once

#include <optional>
#include <string>

#include "CrewTypes.h"
#include "Procedure.h"

namespace vc::domain {

enum class ProcedureState { Running, Completed, Aborted };

/**
 * Executes a procedure: the callouts are made by the pilot monitoring when their condition is met, the orders are given
 * by the pilot flying with the primary button. Orders done manually are skipped. An order given too early is answered
 * once ("check speed"), whatever the number of presses: the pilot flying gives it again when it becomes possible.
 */
class ProcedureRunner {
public:
    explicit ProcedureRunner(Procedure procedure);

    /** Callouts and orders done by the pilot flying, to be called at each update while the procedure is relevant */
    CrewOutput update(const VariableReader& aircraft);

    /**
     * Primary: the next order (if available, otherwise the "unavailable" answer). Secondary: abort if possible,
     * otherwise skip the pending order.
     */
    CrewOutput input(CrewInput input, const VariableReader& aircraft);

    /** Identifier of the next order the primary button gives, if the procedure is running */
    [[nodiscard]] std::optional<std::string> nextOrderId() const;
    /** Phrase the pilot flying says to give the next order (what the primary button stands for), if any */
    [[nodiscard]] std::optional<PhraseId> nextOrderPhrase() const;
    [[nodiscard]] std::optional<std::string> currentStepId() const;
    /** The next order can be given now (always true for an order without condition) */
    [[nodiscard]] bool nextOrderAvailable(const VariableReader& aircraft) const;

    [[nodiscard]] ProcedureState state() const { return state_; }
    [[nodiscard]] std::size_t stepIndex() const { return stepIndex_; }
    [[nodiscard]] const std::string& id() const { return procedure_.id; }

    void complete() { state_ = ProcedureState::Completed; }
    void reset();

private:
    [[nodiscard]] std::optional<std::size_t> nextOrderIndex() const;
    void forgetStaleWaitingOrder(const VariableReader& aircraft);
    void executeOrder(const OrderStep& order, const VariableReader& aircraft, CrewOutput& output) const;
    void advance();

    Procedure procedure_;
    std::size_t stepIndex_ = 0;
    ProcedureState state_ = ProcedureState::Running;
    /** The order the pilot flying gave too early (answered "check speed"), not answered again */
    std::optional<std::string> waitingOrder_;
};

}  // namespace vc::domain
