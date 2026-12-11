#pragma once

#include "application/crew/LoadSheetBuilder.h"
#include "application/crew/PreflightTiming.h"
#include "domain/Sop.h"

namespace vc::app::crew {

/**
 * Preflight elapsed time of the dispatcher (EOBT - 10 minutes: 15 minutes into the 30 minutes of the preparation); it
 * scales with the preflight of the aircraft (scaledPreflightTime), e.g. 10 minutes of a 20 minute preparation
 */
inline constexpr domain::TimeMs DISPATCHER_AT_MS = 15 * 60 * 1000;
/** Pause after the door knock before the dispatcher speaks, in milliseconds */
inline constexpr int DISPATCHER_KNOCK_PAUSE_MS = 900;

/**
 * The dispatcher brings the final load sheet (setting "Dispatcher (load sheet)"), once per flight, 15 minutes into the
 * preflight (EOBT - 10 minutes, same clock as the cabin events): the door knock, a greeting with the sheet, the captain
 * thanks him, and the sheet itself, a snapshot of the simulator taken at that moment (`CrewOutput::loadSheet`, see
 * buildLoadSheet and the `LoadSheetProfile` of the aircraft). The session opens the window when the dispatcher starts to speak and handles the signature (see
 * CrewSession). The crew does not wait for the captain: the flows go on while the sheet is open. With the setting off
 * (the variable domain::session::DispatcherEnabled is 0) nothing happens; the dispatcher comes later in the preflight if
 * it is turned on after the time.
 */
class DispatcherMonitor final : public domain::CalloutMonitor {
public:
    explicit DispatcherMonitor(LoadSheetProfile profile);

    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override;

private:
    LoadSheetProfile profile_;
    bool arrived_ = false;
};

}  // namespace vc::app::crew
