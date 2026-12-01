#pragma once

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ChecklistRunner.h"
#include "CrewEvent.h"
#include "CrewState.h"
#include "FlowRunner.h"
#include "ProcedureRunner.h"
#include "Sop.h"

namespace vc::domain {

/**
 * The virtual crew of one flight (aggregate root): executes the SOP of the aircraft. The user is the pilot flying, the
 * virtual crew member is the pilot monitoring. Deterministic: the time and the aircraft state are inputs.
 */
class Crew final : private CrewState, private CrewControl {
public:
    explicit Crew(std::unique_ptr<Sop> sop);

    /** Advances the crew: procedures, phases, flows, checks, checklists, callouts */
    CrewOutput update(TimeMs now, const VariableReader& aircraft, Seat virtualSeat);

    /** A button press of the pilot flying */
    CrewOutput handle(CrewInput input, TimeMs now, const VariableReader& aircraft, Seat virtualSeat);

    /** Starts a flight with the cockpit preparation (Idle → Preflight); false if a flight is in progress */
    bool startFlight(TimeMs now);

    /** The pilot flying performs the briefing; false if not expected now */
    std::optional<CrewOutput> performBriefing(BriefingKind kind, const BriefingValues& values, TimeMs now,
                                              const VariableReader& aircraft, Seat virtualSeat);

    /** Ends the flight (back to Idle) */
    void reset(TimeMs now);

    // Queries
    [[nodiscard]] FlightPhase phase() const override { return phase_; }
    [[nodiscard]] PrimaryAction nextPrimaryAction(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    [[nodiscard]] const ChecklistRunner& checklistRunner() const { return checklistRunner_; }
    [[nodiscard]] const FlowRunner& flowRunner() const { return flowRunner_; }
    [[nodiscard]] const std::set<std::string>& doneChecklists() const { return doneChecklists_; }
    [[nodiscard]] std::optional<std::string> runningCheckId() const;
    [[nodiscard]] bool briefingDone(BriefingKind kind) const { return isBriefingDone(kind); }
    /** The state of the crew as seen by the SOP */
    [[nodiscard]] const CrewState& state() const { return *this; }
    /** Events since the last call */
    CrewEvents takeEvents();

private:
    // CrewState
    [[nodiscard]] bool isChecklistDone(const std::string& id) const override;
    [[nodiscard]] bool isChecklistRunning() const override { return checklistRunner_.running(); }
    [[nodiscard]] bool isFlowDone(const std::string& id) const override;
    [[nodiscard]] bool isFlowStarted(const std::string& id) const override;
    [[nodiscard]] bool isCheckDone(const std::string& id) const override;
    [[nodiscard]] bool isCheckRunning() const override;
    [[nodiscard]] bool isBriefingDone(BriefingKind kind) const override;
    [[nodiscard]] const ProcedureRunner* procedure(const std::string& id) const override;
    [[nodiscard]] bool busy() const override;

    // CrewControl
    void resetProcedure(const std::string& id) override;
    void completeProcedure(const std::string& id) override;
    void forgetChecklist(const std::string& id) override;
    void forgetCheck(const std::string& id) override;
    void forgetFlow(const std::string& id) override;

    [[nodiscard]] SopContext context(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    void enterPhase(FlightPhase phase, const SopContext& context, CrewOutput& output);
    void executePrimary(const PrimaryAction& action, const SopContext& context, CrewOutput& output);
    void startFlow(const std::string& id, TimeMs now);
    void trackFlows();
    void resetFlight();
    void log(TimeMs time, CrewEvent::Type type, std::string text);
    ProcedureRunner* findProcedure(const std::string& id);
    InteractiveCheck* findCheck(const std::string& id);
    [[nodiscard]] const Checklist* findChecklist(const std::string& id) const;

    std::unique_ptr<Sop> sop_;
    std::vector<ProcedureRunner> procedures_;
    std::vector<FlowDefinition> flows_;
    std::vector<Checklist> checklists_;
    std::vector<std::unique_ptr<InteractiveCheck>> checks_;
    std::vector<std::unique_ptr<CalloutMonitor>> monitors_;

    FlightPhase phase_ = FlightPhase::Idle;
    ChecklistRunner checklistRunner_;
    FlowRunner flowRunner_;
    std::set<std::string> doneChecklists_;
    /** Flows started in this flight */
    std::set<std::string> startedFlows_;
    std::set<std::string> doneFlows_;
    std::set<BriefingKind> doneBriefings_;
    CrewEvents events_;
};

}  // namespace vc::domain
