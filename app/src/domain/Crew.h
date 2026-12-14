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

/** Name under which the SOP reads a numeric value of a briefing, e.g. briefingVariable(Takeoff, "flaps") */
std::string briefingVariable(BriefingKind kind, const std::string& key);

/**
 * The virtual crew of one flight (aggregate root): executes the SOP of the aircraft. The user is the pilot flying, the
 * virtual crew member is the pilot monitoring. Deterministic: the time and the aircraft state are inputs.
 */
class Crew final : private CrewState, private CrewControl {
public:
    explicit Crew(std::unique_ptr<Sop> sop);

    /**
     * Advances the crew: procedures, phases, flows, checks, checklists, callouts. `speaking`: somebody speaks or is about
     * to (the speech of the previous outputs has not been played yet): the flows wait, and a checklist is complete only
     * when its last phrase has been said.
     */
    CrewOutput update(TimeMs now, const VariableReader& aircraft, Seat virtualSeat, bool speaking = false);

    /**
     * A button press of the pilot flying. The secondary button calls the go-around while it is available
     * (goAroundAvailable()), also over a checklist being read (but not over a discrepancy, which it skips).
     */
    CrewOutput handle(CrewInput input, TimeMs now, const VariableReader& aircraft, Seat virtualSeat);

    /** An order of a procedure the pilot flying can give out of sequence now (voice recognition) */
    struct FreeOrder {
        std::string procedure;
        std::string id;
        PhraseId phrase;
    };
    /** The orders that can be given now besides what the primary button does (none while a checklist is read) */
    [[nodiscard]] std::vector<FreeOrder> freeOrders(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    /** The pilot flying gives one of freeOrders() by voice; empty if it is not possible now */
    CrewOutput giveFreeOrder(const std::string& procedure, const std::string& id, TimeMs now,
                             const VariableReader& aircraft, Seat virtualSeat);
    /** The go-around can be called now (see Sop::goAroundAvailable) */
    [[nodiscard]] bool goAroundAvailable(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    /** What the pilot flying says to call the go-around by voice */
    [[nodiscard]] std::vector<PhraseId> goAroundPhrases() const { return sop_->goAroundPhrases(); }
    /**
     * The pilot flying calls the go-around ("go around, flaps"): the crew goes to the go-around phase, drops what it was
     * doing (the landing checklist) and gives the first order of the procedure (the flaps one step up). Empty if it is
     * not available.
     */
    CrewOutput goAround(TimeMs now, const VariableReader& aircraft, Seat virtualSeat);
    /** At the minimums the pilot flying can say "continue" (see Sop::minimumsContinueAvailable) */
    [[nodiscard]] bool minimumsContinueAvailable(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    /** "Continue" at the minimums: the pilot monitoring answers "check". Empty if it is not available. */
    CrewOutput continueAtMinimums(TimeMs now, const VariableReader& aircraft, Seat virtualSeat);

    /** Starts a flight with the cockpit preparation (Idle → Preflight); false if a flight is in progress */
    bool startFlight(TimeMs now);

    /**
     * The pilot flying performs the briefing; nullopt if not expected now. `spokenByUser`: the captain said the
     * briefing aloud (voice recognition), so the crew does not read it again: the values are stored and the briefing
     * is done, the output has no speech.
     */
    std::optional<CrewOutput> performBriefing(BriefingKind kind, const BriefingValues& values, TimeMs now,
                                              const VariableReader& aircraft, Seat virtualSeat,
                                              bool spokenByUser = false);
    /** The answer of the pilot monitoring when the captain starts a briefing aloud, with its gestures */
    [[nodiscard]] Utterances spokenBriefingStart(BriefingKind kind, TimeMs now, const VariableReader& simulator,
                                                 Seat virtualSeat);

    /**
     * Forces the phase one step back (-1) or forward (+1) in the SOP phase sequence: cancels what the crew is doing and
     * lets the SOP mark what is skipped as done (or forget what is done again). nullopt in Idle or at the ends of the
     * sequence.
     */
    std::optional<CrewOutput> stepPhase(int direction, TimeMs now, const VariableReader& aircraft, Seat virtualSeat);

    /** Ends the flight (back to Idle) */
    void reset(TimeMs now);

    /** Speeds up the preflight countdown (or back to normal); false if not possible now (not in the preflight, busy) */
    bool togglePreflightAcceleration();

    /** Speed factor of the preflight countdown when accelerated */
    static constexpr int PREFLIGHT_ACCELERATION = 30;

    // Queries
    [[nodiscard]] FlightPhase phase() const override { return phase_; }
    [[nodiscard]] PrimaryAction nextPrimaryAction(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    /**
     * What the pilot flying says now to do what the primary button does (voice recognition): the request of the
     * checklist, the order, the response to the item being read. Empty if there is nothing to say or the action has no
     * phrase of its own (the label of the action stands for it).
     */
    [[nodiscard]] std::vector<PhraseId> primarySpeech(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    /**
     * Other ways to say the response to the checklist item being read (voice recognition): "down three green" for
     * "Down". English text, empty if there are none or no checklist waits for a response.
     */
    [[nodiscard]] std::vector<std::string> primarySpeechAlternatives(const VariableReader& aircraft) const;
    [[nodiscard]] const ChecklistRunner& checklistRunner() const { return checklistRunner_; }
    [[nodiscard]] const FlowRunner& flowRunner() const { return flowRunner_; }
    [[nodiscard]] const std::set<std::string>& doneChecklists() const { return doneChecklists_; }
    [[nodiscard]] const std::set<std::string>& doneFlows() const { return doneFlows_; }
    [[nodiscard]] std::optional<std::string> runningCheckId() const;
    [[nodiscard]] bool briefingDone(BriefingKind kind) const { return isBriefingDone(kind); }
    /** The values the briefing was performed with (as the SOP stores them), nullptr if it was not performed */
    [[nodiscard]] const BriefingValues* briefingValues(BriefingKind kind) const {
        const auto it = briefings_.find(kind);
        return it == briefings_.end() ? nullptr : &it->second;
    }
    /** The briefing is expected now and not performed yet */
    [[nodiscard]] bool briefingAvailable(BriefingKind kind) const {
        return !isBriefingDone(kind) && sop_->briefingAvailable(kind, phase_);
    }
    [[nodiscard]] TimeMs preflightRemainingMs() const override { return preflightRemainingMs_; }
    [[nodiscard]] TimeMs preflightDurationMs() const override { return sop_->preflightDurationMs(); }
    [[nodiscard]] bool preflightAccelerated() const { return preflightAccelerated_; }
    /** The state of the crew as seen by the SOP */
    [[nodiscard]] const CrewState& state() const { return *this; }
    /** Events since the last call */
    CrewEvents takeEvents();

private:
    // CrewState
    [[nodiscard]] bool isPreflightComplete() const override;
    [[nodiscard]] TimeMs preflightElapsedMs() const override;
    [[nodiscard]] bool isChecklistDone(const std::string& id) const override;
    [[nodiscard]] bool isChecklistRunning() const override {
        return checklistRunner_.running() || completingChecklist_.has_value();
    }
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
    void completeChecklist(const std::string& id) override;
    void completeFlow(const std::string& id) override;
    void completeCheck(const std::string& id) override;

    [[nodiscard]] SopContext context(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const;
    void enterPhase(FlightPhase phase, const SopContext& context, CrewOutput& output, bool forced = false);
    void executePrimary(const PrimaryAction& action, const SopContext& context, CrewOutput& output);
    CrewOutput callGoAround(const SopContext& context);
    void startFlow(const std::string& id, TimeMs now);
    void updatePreflight(TimeMs now);
    /** Takes the checklist the runner has finished: it is complete when its last phrase has been said */
    void collectCompletedChecklist();
    void commitCompletedChecklist(TimeMs now);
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

    std::vector<PreflightEvent> preflightSchedule_;

    FlightPhase phase_ = FlightPhase::Idle;
    TimeMs preflightRemainingMs_ = 0;
    bool preflightAccelerated_ = false;
    std::size_t startedPreflightEvents_ = 0;
    std::optional<TimeMs> lastUpdate_;
    ChecklistRunner checklistRunner_;
    /** Checklist whose last phrases are being said: marked done when the speech is over */
    std::optional<std::string> completingChecklist_;
    FlowRunner flowRunner_;
    std::set<std::string> doneChecklists_;
    /** Flows started in this flight */
    std::set<std::string> startedFlows_;
    std::set<std::string> doneFlows_;
    std::set<BriefingKind> doneBriefings_;
    /** Values of the briefings performed, read by the SOP as "VC:BRIEFING:TAKEOFF:<key>" / "VC:BRIEFING:APPROACH:<key>" */
    std::map<BriefingKind, BriefingValues> briefings_;
    CrewEvents events_;
};

}  // namespace vc::domain
