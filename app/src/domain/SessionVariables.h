#pragma once

#include <string_view>

namespace vc::domain::session {

/**
 * Variables answered by the application session (not by the simulator): what the SOP needs to know about the
 * settings and the speech without depending on them. The values are 1 or 0; an aircraft reader that does not know them (NaN)
 * means the default: cabin crew and dispatcher on, cabin channel idle.
 */

/** Setting "Cabin crew": the flight attendant takes part in the flight */
inline constexpr std::string_view CabinCrewEnabled = "VC:SETTING:CABIN_CREW";
/** Setting "Dispatcher (load sheet)": the dispatcher brings the load sheet before the departure */
inline constexpr std::string_view DispatcherEnabled = "VC:SETTING:DISPATCHER";
/** A cabin PA is playing or waiting on the cabin channel */
inline constexpr std::string_view CabinBusy = "VC:SPEECH:CABIN_BUSY";

}  // namespace vc::domain::session
