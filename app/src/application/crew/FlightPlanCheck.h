#pragma once

#include <string>

#include "domain/FlightPlan.h"

namespace vc::app::crew {

/** An OFP older than this is not the plan of this flight */
inline constexpr long long FLIGHT_PLAN_MAX_AGE_S = 24 * 3600;

/** The ICAO type in the ATC MODEL of the simulator ("B38M", or a localisation key "TT:ATCCOM.AC_MODEL_B38M.0.text"), empty if unknown */
std::string aircraftIcaoOf(const std::string& atcModel);

/** Aircraft types of the same family ("B38M" and "B737", "A20N" and "A320") are the same aircraft for the plan */
bool sameAircraftFamily(const std::string& icaoA, const std::string& icaoB);

/**
 * Whether the plan can be used for the aircraft loaded: not older than 24 hours (a plan without time is not accepted)
 * and of the same aircraft family (not checked when the loaded type is unknown or the plan gives none). `reason` tells why not.
 */
bool flightPlanUsable(const domain::FlightPlan& plan, long long nowUnix, const std::string& loadedIcao,
                      std::string& reason);

}  // namespace vc::app::crew
