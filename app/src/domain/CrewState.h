#pragma once

#include <string>

#include "FlightPhase.h"
#include "ProcedureRunner.h"

namespace vc::domain {

enum class BriefingKind { Takeoff, Approach };

/** Read-only state of the crew in the current flight, used by the SOP to decide what comes next */
class CrewState {
public:
    virtual ~CrewState() = default;

    [[nodiscard]] virtual FlightPhase phase() const = 0;
    /** Time elapsed since the start of the preflight, in milliseconds (the countdown may be accelerated); 0 outside it */
    [[nodiscard]] virtual TimeMs preflightElapsedMs() const { return 0; }
    /** Time left of the preflight countdown, in milliseconds (the countdown may be accelerated); 0 outside it */
    [[nodiscard]] virtual TimeMs preflightRemainingMs() const { return 0; }
    /** Duration of the preflight countdown of the aircraft, in milliseconds; 0 if the SOP has none */
    [[nodiscard]] virtual TimeMs preflightDurationMs() const { return 0; }
    /** The preflight countdown is over and every preflight flow has been performed */
    [[nodiscard]] virtual bool isPreflightComplete() const = 0;
    [[nodiscard]] virtual bool isChecklistDone(const std::string& id) const = 0;
    [[nodiscard]] virtual bool isChecklistRunning() const = 0;
    /** The flow is completed in this flight */
    [[nodiscard]] virtual bool isFlowDone(const std::string& id) const = 0;
    /** The flow is completed, being performed or queued in this flight */
    [[nodiscard]] virtual bool isFlowStarted(const std::string& id) const = 0;
    [[nodiscard]] virtual bool isCheckDone(const std::string& id) const = 0;
    [[nodiscard]] virtual bool isCheckRunning() const = 0;
    [[nodiscard]] virtual bool isBriefingDone(BriefingKind kind) const = 0;
    /** The runner of the procedure, nullptr if the SOP has no such procedure */
    [[nodiscard]] virtual const ProcedureRunner* procedure(const std::string& id) const = 0;
    /** A flow, a check or a checklist is in progress */
    [[nodiscard]] virtual bool busy() const = 0;
};

/** Changes of the crew state the SOP may request on a phase change, e.g. reset the approach for a new approach */
class CrewControl {
public:
    virtual ~CrewControl() = default;

    virtual void resetProcedure(const std::string& id) = 0;
    virtual void completeProcedure(const std::string& id) = 0;
    /** The checklist will be read again, e.g. the landing checklist after a go-around */
    virtual void forgetChecklist(const std::string& id) = 0;
    virtual void forgetCheck(const std::string& id) = 0;
    virtual void forgetFlow(const std::string& id) = 0;
    /** Marks the checklist, flow or check as done without performing it (a phase skipped by the user) */
    virtual void completeChecklist(const std::string& id) = 0;
    virtual void completeFlow(const std::string& id) = 0;
    virtual void completeCheck(const std::string& id) = 0;
};

}  // namespace vc::domain
