#pragma once

#include <string>
#include <vector>

#include "domain/Checklist.h"

namespace vc::a32x {

namespace checklist {

/**
 * The normal checklists of the Airbus SOP (Iberia Virtual A320 Family Operations Manual and the vEZY normal checklist):
 * COCKPIT PREPARATION, BEFORE START, AFTER START, TAXI, LINE-UP, APPROACH, LANDING, AFTER LANDING, PARKING and SECURING THE
 * AIRCRAFT. There is no checklist after the takeoff.
 */
inline const std::string CockpitPreparation = "cockpitPreparation";
inline const std::string BeforeStart = "beforeStart";
inline const std::string AfterStart = "afterStart";
inline const std::string Taxi = "taxi";
inline const std::string LineUp = "lineUp";
/** The Airbus approach checklist, read during the descent preparation */
inline const std::string Approach = "approach";
inline const std::string Landing = "landing";
inline const std::string AfterLanding = "afterLanding";
inline const std::string Parking = "parking";
inline const std::string Securing = "securing";

}  // namespace checklist

/**
 * The normal checklists of the A320 family, Airbus wording (docs/research/a320-normal-procedures-notes.md, "Checklist
 * structure of the new SOP"). The pilot monitoring reads the challenges, the responses state the actual configuration.
 */
std::vector<domain::Checklist> normalChecklists();

}  // namespace vc::a32x
