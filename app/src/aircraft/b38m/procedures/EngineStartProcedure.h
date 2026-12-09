#pragma once

#include <string>

#include "domain/Procedure.h"

namespace vc::b38m {

inline const std::string ENGINE_START_PROCEDURE_ID = "engineStart";

/**
 * Engine start led by the pilot monitoring, Boeing 737 MAX SOP (FCOM normal procedures "Engine start"): the pilot
 * monitoring reads the start order of the pilot flying, who is the captain.
 *
 * - PF: "Start engine two" (or one, in the order of the takeoff briefing: "2 then 1" by default), PM: "Check", sets the
 *   pack switches OFF (first engine only) and the start switch of the engine to GND
 * - The captain moves the engine start lever to IDLE himself, the PM calls "Starter cutout" (EngineStartMonitor)
 * - Once the first engine has started (combustion, N2 stable, starter cut out): the same for the other engine, without
 *   the packs
 *
 * The four orders (first and second engine, each of the two engines) are the steps of the procedure; the steps the
 * briefed order does not use are skipped. An engine started by the captain (start switch at GND by hand, starter
 * engaged, running) makes its order done, whatever the briefed order.
 */
domain::Procedure engineStartProcedure();

}  // namespace vc::b38m
