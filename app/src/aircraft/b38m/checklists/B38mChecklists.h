#pragma once

#include <string>
#include <vector>

#include "domain/Checklist.h"

namespace vc::b38m {

/** Identifiers of the normal checklists of the 737 MAX */
namespace checklist {

inline const std::string BeforeStart = "beforeStart";
inline const std::string BeforeTaxi = "beforeTaxi";
inline const std::string BeforeTakeoff = "beforeTakeoff";
inline const std::string AfterTakeoff = "afterTakeoff";
inline const std::string Descent = "descent";
inline const std::string Approach = "approach";
inline const std::string Landing = "landing";
inline const std::string Shutdown = "shutdown";
inline const std::string Secure = "secure";

}  // namespace checklist

/** Name under which the checklists read the state of a check of the crew, e.g. the flight control check */
inline const std::string FLIGHT_CONTROLS_CHECKED = "VC:CHECK_DONE:flightControlCheck";

/**
 * The normal checklist of the Boeing 737 MAX (QRH, Normal Checklists). The responder of each item is the one of the
 * checklist: C (captain), F/O (first officer), PF, PM or Both.
 */
std::vector<domain::Checklist> normalChecklists();

}  // namespace vc::b38m
