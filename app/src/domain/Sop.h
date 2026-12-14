#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Checklist.h"
#include "CrewState.h"
#include "Flow.h"
#include "Procedure.h"

namespace vc::domain {

/** Everything the SOP needs to decide */
struct SopContext {
    TimeMs now = 0;
    const VariableReader& aircraft;
    const CrewState& crew;
    /** Seat of the virtual crew member, the user occupies the other one */
    Seat virtualSeat = Seat::FirstOfficer;
};

/** What the next press on the primary button does (the response to a checklist is handled by the crew) */
struct PrimaryAction {
    enum class Kind { None, RequestChecklist, StartFlow, StartCheck, Order };

    Kind kind = Kind::None;
    /** Checklist, flow, check or procedure identifier */
    std::string target;
    /** Shown in the UI, e.g. "BEFORE TAKEOFF checklist", "Gear up" */
    std::string label;
    /** Said by the pilot flying when starting a flow, e.g. "Taxi lights off" */
    std::optional<PhraseId> phrase;
    /** Phase entered when the action is done, e.g. Takeoff with the takeoff announcement */
    std::optional<FlightPhase> enterPhase;

    static PrimaryAction none() { return {}; }
    static PrimaryAction checklist(std::string id, std::string label) {
        return {Kind::RequestChecklist, std::move(id), std::move(label), std::nullopt, std::nullopt};
    }
    static PrimaryAction flow(std::string id, std::string label, std::optional<PhraseId> phrase = std::nullopt,
                              std::optional<FlightPhase> enterPhase = std::nullopt) {
        return {Kind::StartFlow, std::move(id), std::move(label), std::move(phrase), enterPhase};
    }
    static PrimaryAction check(std::string id, std::string label) {
        return {Kind::StartCheck, std::move(id), std::move(label), std::nullopt, std::nullopt};
    }
    static PrimaryAction order(std::string procedureId, std::string label,
                               std::optional<FlightPhase> enterPhase = std::nullopt) {
        return {Kind::Order, std::move(procedureId), std::move(label), std::nullopt, enterPhase};
    }
};

/** A flow performed automatically once per flight when its trigger occurs (no trigger: started by the primary button) */
struct FlowDefinition {
    Flow flow;
    std::function<bool(const SopContext&)> trigger;
};

/** A check started by the pilot flying and watched by the pilot monitoring, e.g. the flight control check */
class InteractiveCheck {
public:
    virtual ~InteractiveCheck() = default;

    [[nodiscard]] virtual std::string id() const = 0;
    virtual CrewOutput start() = 0;
    virtual CrewOutput update(const SopContext& context) = 0;
    /** Ended by the pilot flying with the secondary button, considered done */
    virtual void skip() = 0;
    virtual void reset() = 0;
    [[nodiscard]] virtual bool running() const = 0;
    [[nodiscard]] virtual bool done() const = 0;
    /** Something for the log of the diagnostics (e.g. what the pedals read), empty if nothing; taken once */
    virtual std::string takeNote() { return {}; }
};

/** Callouts made in the background, e.g. engine start, "one thousand to go", rollout */
class CalloutMonitor {
public:
    virtual ~CalloutMonitor() = default;

    virtual CrewOutput update(const SopContext& context) = 0;
    virtual void reset() = 0;
};

/** A flow of the pilot monitoring performed at a given time of the preflight, e.g. the exterior inspection */
struct PreflightEvent {
    /** Time after the start of the preflight, in milliseconds */
    TimeMs atMs = 0;
    /** A flow of Sop::flows(), without trigger */
    std::string flowId;
};

/** Values entered for a briefing, by field identifier */
using BriefingValues = std::map<std::string, std::string>;

/**
 * The standard operating procedures of an aircraft, provided by its aircraft module: the policy of the crew. The crew
 * (aggregate) executes it.
 */
class Sop {
public:
    virtual ~Sop() = default;

    /** The phase to enter now, nullopt to stay in the current phase. Called until it returns nullopt. */
    [[nodiscard]] virtual std::optional<FlightPhase> nextPhase(const SopContext& context) const = 0;

    /** Reaction to a phase change, e.g. reset the approach procedure on a new approach */
    virtual CrewOutput onPhaseChanged(FlightPhase from, FlightPhase to, const SopContext& context,
                                      CrewControl& control) const = 0;

    /**
     * The phases the user can step through with the previous / next phase buttons, in order. By default all the phases
     * but Idle, in the order of the enumeration.
     */
    [[nodiscard]] virtual std::vector<FlightPhase> phaseSequence() const {
        std::vector<FlightPhase> phases;
        for (int phase = static_cast<int>(FlightPhase::Idle) + 1; phase <= static_cast<int>(FlightPhase::Securing);
             ++phase) {
            phases.push_back(static_cast<FlightPhase>(phase));
        }
        return phases;
    }

    /**
     * The user forced the phase (called after onPhaseChanged): mark as done what belongs to the skipped phases
     * (forward) or forget what must be done again (backward).
     */
    virtual void onPhaseForced(FlightPhase from, FlightPhase to, const SopContext& context,
                               CrewControl& control) const {
        (void)from;
        (void)to;
        (void)context;
        (void)control;
    }

    /**
     * Duration of the cockpit preparation, counted down from the start of the flight (simulation time, can be
     * accelerated). 0: no preflight countdown.
     */
    [[nodiscard]] virtual TimeMs preflightDurationMs() const { return 0; }
    /** Flows of the pilot monitoring during the preflight, sorted by time */
    [[nodiscard]] virtual std::vector<PreflightEvent> preflightSchedule() const { return {}; }

    [[nodiscard]] virtual std::vector<Procedure> procedures() const = 0;
    /** The procedures which are not running at the start of a flight (started by onPhaseChanged) */
    [[nodiscard]] virtual std::vector<std::string> initiallyCompletedProcedures() const { return {}; }
    /** The procedure receives the updates (callouts) */
    [[nodiscard]] virtual bool isProcedureActive(const std::string& id, const SopContext& context) const = 0;

    [[nodiscard]] virtual std::vector<FlowDefinition> flows() const = 0;
    [[nodiscard]] virtual std::vector<Checklist> checklists() const = 0;
    [[nodiscard]] virtual std::vector<std::unique_ptr<InteractiveCheck>> createChecks() const = 0;
    [[nodiscard]] virtual std::vector<std::unique_ptr<CalloutMonitor>> createMonitors() const = 0;

    /** What the primary button does now (no checklist is being read) */
    [[nodiscard]] virtual PrimaryAction primaryAction(const SopContext& context) const = 0;

    /** The procedure whose pending order the secondary button skips or aborts, empty if none */
    [[nodiscard]] virtual std::optional<std::string> activeOrderProcedure(const SopContext& context) const = 0;

    /**
     * The procedure whose orders the pilot flying can also give out of sequence now (voice recognition: the gear down at
     * any time of the approach, see ProcedureRunner::freeOrders), empty if none
     */
    [[nodiscard]] virtual std::optional<std::string> freeOrderProcedure(const SopContext& context) const {
        (void)context;
        return std::nullopt;
    }

    /**
     * The pilot flying can call the go-around now (secondary button, or "go around, flaps" by voice): on the final
     * approach with the gear down, until the touchdown. By default never.
     */
    [[nodiscard]] virtual bool goAroundAvailable(const SopContext& context) const {
        (void)context;
        return false;
    }
    /** The go-around procedure the call starts (its first order is given at once) */
    [[nodiscard]] virtual std::string goAroundProcedureId() const { return "goAround"; }
    /** What the pilot flying says to call the go-around, by voice, the main form first */
    [[nodiscard]] virtual std::vector<PhraseId> goAroundPhrases() const { return {"goAroundFlaps"}; }

    /**
     * The aircraft is at the minimums (or about to be, below the approach): the pilot flying can say "continue", the
     * pilot monitoring answers "check". By default never.
     */
    [[nodiscard]] virtual bool minimumsContinueAvailable(const SopContext& context) const {
        (void)context;
        return false;
    }

    /**
     * The briefing can be performed in this phase (the panels offer it). By default the takeoff briefing during the
     * cockpit preparation and the approach briefing from the cruise to the approach.
     */
    [[nodiscard]] virtual bool briefingAvailable(BriefingKind kind, FlightPhase phase) const {
        if (kind == BriefingKind::Takeoff) {
            return phase == FlightPhase::Preflight || phase == FlightPhase::TakeoffBriefing ||
                   phase == FlightPhase::BeforeStart;
        }
        return phase == FlightPhase::Cruise || phase == FlightPhase::DescentPreparation ||
               phase == FlightPhase::Descent || phase == FlightPhase::Approach;
    }

    /**
     * Values of a briefing as read by the SOP ("VC:BRIEFING:<kind>:<key>", numeric), e.g. "MAX" → "4". By default the
     * values entered.
     */
    [[nodiscard]] virtual BriefingValues briefingVariables(BriefingKind kind, BriefingValues values) const {
        (void)kind;
        return values;
    }

    /** The briefing said by the pilot flying, with the questions and answers */
    [[nodiscard]] virtual Utterances briefingSpeech(BriefingKind kind, const BriefingValues& values,
                                                    const SopContext& context) const = 0;

    /**
     * The answer of the pilot monitoring when the captain starts a briefing aloud ("Are you ready for the departure
     * briefing?"): by default "Go ahead.", the module may add gestures (e.g. a page of the CDU to follow it)
     */
    [[nodiscard]] virtual Utterances spokenBriefingStart(BriefingKind kind, const SopContext& context) const {
        (void)kind;
        (void)context;
        return {Utterance::pm("goAhead")};
    }
};

}  // namespace vc::domain
