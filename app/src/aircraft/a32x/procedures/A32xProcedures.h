#pragma once

#include <string>

#include "domain/Procedure.h"

namespace vc::a32x {

inline const std::string TAKEOFF_PROCEDURE_ID = "takeoff";
inline const std::string APPROACH_PROCEDURE_ID = "approach";
inline const std::string GO_AROUND_PROCEDURE_ID = "goAround";

/**
 * Takeoff and initial climb, Airbus SOP (the user's notes, section "Takeoff"). The user is the pilot flying, the virtual
 * crew member the pilot monitoring:
 *
 * - PF: "Takeoff" (primary button)
 * - PM: "Thrust set" (thrust levers at the FLX/MCT or TOGA detent, before 80 kt), "One hundred knots", "V1", "Rotate"
 *   (from the departure briefing, otherwise the MCDU values N_MISC_PERF_TO_V1/VR)
 * - PM: "Positive climb", PF: "Gear up", PM: gear lever up
 * - PF: "Flaps two" / "Flaps one" at the F speed, "Flaps zero" at the S speed (PM: flaps, and ground spoilers disarmed
 *   with the last one). The positions the takeoff configuration does not use are skipped (CONF 1+F has no F speed).
 * - Secondary button before V1: PF: "Stop" (rejected takeoff)
 */
domain::Procedure takeoffProcedure();

/**
 * Approach configuration: PF orders "Flaps one", "Flaps two", "Gear down", "Flaps three", "Full flaps" (the latter only
 * when CONF FULL is briefed, the default). The PM selects. The lights, ground spoilers and autobrake of the gear down are
 * a flow (A32xFlows). Orders done manually are skipped.
 */
domain::Procedure approachProcedure();

/**
 * Go-around: PF: "Go around, flaps", PM: flaps one step up; PM: "Positive climb", PF: "Gear up"; then "Flaps one" and
 * "Flaps zero" at the F and S speeds (no stop at flaps 2).
 */
domain::Procedure goAroundProcedure();

/** Label of an order of the procedures, shown in the UI */
std::string orderLabel(const std::string& orderId);

}  // namespace vc::a32x
