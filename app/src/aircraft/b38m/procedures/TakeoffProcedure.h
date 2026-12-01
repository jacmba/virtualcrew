#pragma once

#include <string>

#include "domain/Procedure.h"

namespace vc::b38m {

inline const std::string TAKEOFF_PROCEDURE_ID = "takeoff";

/**
 * Takeoff and initial climb, Boeing 737 MAX SOP:
 *
 * - PF: "Takeoff" (announce), PM: thrust set
 * - PM: "Eighty knots", "V1", "Rotate"
 * - PM: "Positive rate" (vertical speed positive, radio altitude increasing); PF: "Gear up", PM: gear up
 * - Flaps retraction on the flaps schedule: PF: "Flaps one", "Flaps up"; PM: sets and confirms
 * - Secondary before V1: PF: "Reject" (rejected takeoff)
 */
domain::Procedure takeoffProcedure();

/** Label of an order of the procedures, shown in the UI */
std::string orderLabel(const std::string& orderId);

}  // namespace vc::b38m
