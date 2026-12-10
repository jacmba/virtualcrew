#pragma once

#include <string>
#include <vector>

#include "domain/Checklist.h"

namespace vc::a32x {

namespace checklist {

/** Before start: "down to the line" (before the clearance) and "below the line" (after it) */
inline const std::string BeforeStartAbove = "beforeStartAbove";
inline const std::string BeforeStartBelow = "beforeStartBelow";
/** Before takeoff: "down to the line" (taxi) and "below the line" (line-up) */
inline const std::string BeforeTakeoffAbove = "beforeTakeoffAbove";
inline const std::string BeforeTakeoffBelow = "beforeTakeoffBelow";
inline const std::string AfterTakeoff = "afterTakeoff";
/** The Airbus approach checklist, read during the descent preparation */
inline const std::string Approach = "approach";
inline const std::string Landing = "landing";
inline const std::string Shutdown = "shutdown";
inline const std::string Secure = "secure";

}  // namespace checklist

/**
 * The normal checklists of the A320 family, Airbus wording (docs/research/airbus-a320-sop.md, section 2, provisional
 * until the Fenix EFB checklist is known). Before start and before takeoff are two requests each.
 */
std::vector<domain::Checklist> normalChecklists();

}  // namespace vc::a32x
