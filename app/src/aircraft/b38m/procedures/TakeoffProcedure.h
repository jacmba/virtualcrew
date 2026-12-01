#pragma once

#include <string>

#include "domain/Procedure.h"

namespace vc::b38m {

inline const std::string TAKEOFF_PROCEDURE_ID = "takeoff";
inline const std::string APPROACH_PROCEDURE_ID = "approach";
inline const std::string GO_AROUND_PROCEDURE_ID = "goAround";

/**
 * Takeoff and initial climb, Boeing 737 MAX SOP (FCTM / FCOM normal procedures "Takeoff"):
 *
 * - PF: "Takeoff" (announcement, the PM sets the landing lights on if not done)
 * - PM: "Thrust set" (thrust levers at the takeoff thrust, before 80 kt)
 * - PM: "Eighty knots", PF: "Checked"
 * - PM: "V1", "Rotate"
 * - PM: "Positive rate" (vertical speed positive, radio altitude increasing), PF: "Gear up", PM: gear up
 * - Above the acceleration height, flaps retraction on the flaps schedule: PF: "Flaps five", "Flaps one", "Flaps up";
 *   PM: sets and confirms. The positions not needed (takeoff flaps 1 or 5) are skipped.
 * - Secondary button before V1: PF: "Reject"
 */
domain::Procedure takeoffProcedure();

/**
 * Approach and landing configuration, Boeing 737 MAX SOP ("Landing configuration" of the FCTM): PF orders
 * "Flaps one", "Flaps five", "Gear down, flaps fifteen" (the PM arms the speedbrake), "Flaps thirty" or
 * "Flaps forty" as briefed. Orders done manually are skipped.
 */
domain::Procedure approachProcedure();

/**
 * Go-around and missed approach, Boeing 737 MAX SOP: PF: "Go-around, flaps fifteen", PM: flaps 15; PM: "Positive rate",
 * PF: "Gear up"; then "Flaps five", "Flaps one", "Flaps up" above the acceleration height.
 */
domain::Procedure goAroundProcedure();

/** Label of an order of the procedures, shown in the UI */
std::string orderLabel(const std::string& orderId);

}  // namespace vc::b38m
