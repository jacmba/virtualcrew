#pragma once

#include <string>
#include <vector>

#include "CrewTypes.h"

namespace vc::domain {

/** Something the crew did, for the log of the UI */
struct CrewEvent {
    enum class Type {
        FlightStarted,
        FlightReset,
        PhaseChanged,
        PhaseForced,
        ChecklistStarted,
        ChecklistCompleted,
        ChecklistStopped,
        FlowStarted,
        CheckStarted,
        Order,
        Briefing,
    };

    TimeMs time = 0;
    Type type = Type::PhaseChanged;
    std::string text;
};

using CrewEvents = std::vector<CrewEvent>;

}  // namespace vc::domain
