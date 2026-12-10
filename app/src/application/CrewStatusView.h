#pragma once

#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "application/VoiceStatus.h"
#include "application/ports/SimulatorPort.h"
#include "domain/ChecklistRunner.h"
#include "domain/FlightPhase.h"

namespace vc::app {

/** An entry of the crew log */
struct LogEntry {
    domain::TimeMs time = 0;
    enum class Kind { Event, Speech, Info } kind = Kind::Info;
    std::string text;
};

/** Read model of the crew for the UIs (query side) */
struct CrewStatusView {
    ConnectionState connection = ConnectionState::Disconnected;
    /** Title of the loaded aircraft, empty if none */
    std::string aircraftTitle;
    /** Id of the active aircraft module, empty if none */
    std::string moduleId;
    /** Display name of the active aircraft module, empty if the aircraft is not supported */
    std::string moduleName;

    domain::FlightPhase phase = domain::FlightPhase::Idle;
    /** What the primary button does, e.g. "BEFORE START checklist", empty if nothing */
    std::string nextAction;
    /** What the primary button does while a checklist or a check is running */
    std::string primaryHint;

    std::string checklistName;
    std::string checklistItem;
    domain::ChecklistStep checklistStep = domain::ChecklistStep::None;
    std::vector<std::string> doneChecklists;

    /** Remaining time of the preflight countdown, in seconds, 0 if none */
    int preflightRemainingS = 0;
    /** Duration of the preflight of the aircraft, in seconds, 0 if it has no preflight countdown */
    int preflightDurationS = 0;
    bool preflightAccelerated = false;

    /** The flow being performed by the pilot monitoring, e.g. "Exterior inspection" */
    std::string flowName;
    std::string flowItem;
    std::string runningCheck;

    bool takeoffBriefingDone = false;
    bool approachBriefingDone = false;
    /** The briefing is expected now (offered by the panels) */
    bool takeoffBriefingAvailable = false;
    bool approachBriefingAvailable = false;

    /** The dispatcher delivered the load sheet, and the captain has signed it */
    bool loadSheetAvailable = false;
    bool loadSheetSigned = false;

    /** Voice recognition: the mute state and what can be said now */
    VoiceStatus voice;

    /** Last entries of the log, the most recent last */
    std::deque<LogEntry> log;
};

/** Observes the read model */
class StatusObserver {
public:
    virtual ~StatusObserver() = default;

    virtual void statusChanged(const CrewStatusView& status) = 0;
};

}  // namespace vc::app
