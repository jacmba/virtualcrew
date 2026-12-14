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
    [[nodiscard]] std::optional<PhraseId> nextOrderPhrase(const VariableReader& aircraft) const;

    /** An order the pilot flying can give now out of sequence (voice recognition) */
    struct FreeOrder {
        std::string id;
        PhraseId phrase;
        bool operator==(const FreeOrder&) const = default;
    };
    /**
     * The orders that can be given now besides the primary button's: the pending ones of a lane that has no pending order
     * before them (the gear down before the next flaps, never the flaps two before the flaps one) and the extra orders of
     * the procedure that are not done. Those not possible yet (too fast) are included: the answer is "check speed".
     */
    [[nodiscard]] std::vector<FreeOrder> freeOrders(const VariableReader& aircraft) const;
    /** The pilot flying gives the free order `id` (one of freeOrders()); empty if it is not one */
    CrewOutput giveFreeOrder(const std::string& id, const VariableReader& aircraft);
    /**
     * The order of the current step is given now, whatever the primary button would do: only when the procedure is at
     * an order step that is not done and possible (the go-around called by the pilot flying). Empty otherwise.
     */
    CrewOutput giveCurrentOrder(const VariableReader& aircraft);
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
