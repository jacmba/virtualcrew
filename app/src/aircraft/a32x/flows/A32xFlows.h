#pragma once

#include <string>
#include <vector>

#include "domain/Sop.h"

namespace vc::a32x {

/** Identifiers of the flows of the pilot monitoring */
namespace flow {

inline const std::string CockpitPreparation = "cockpitPreparationFlow";
/** Before start, below the line: beacon, ALT RPTG, transponder AUTO (and the TCAS of the SSR policy) */
inline const std::string BeforeStart = "beforeStartFlow";
inline const std::string AfterStart = "afterStartFlow";
/** "Clear on the left" of the pilot flying, then "Clear on the right": nose light TAXI, runway turnoff lights */
inline const std::string TaxiLights = "taxiLightsFlow";
inline const std::string LineUp = "lineUpFlow";
inline const std::string GearUpLights = "gearUpLightsFlow";
/** Flaps zero after the takeoff or the go-around: ground spoilers disarmed, nose and runway turnoff lights off */
inline const std::string CleanConfiguration = "cleanConfigurationFlow";
inline const std::string ClimbTenThousand = "climbTenThousandFlow";
inline const std::string DescentTenThousand = "descentTenThousandFlow";
inline const std::string GearDownConfiguration = "gearDownConfigurationFlow";
inline const std::string AfterLanding = "afterLandingFlow";
inline const std::string Shutdown = "shutdownFlow";
inline const std::string Secure = "secureFlow";

}  // namespace flow

/** Duration of the cockpit preparation of the A32X */
inline constexpr domain::TimeMs PREFLIGHT_DURATION_MS = 20 * 60 * 1000;

/**
 * Flows of the pilot monitoring, Airbus A320 family normal procedures (the user's notes, section "A320 normal procedures").
 * The items of the pilot flying (engine master and mode switches for the start, flight controls, thrust levers,
 * parking brake) are left to the user. Controls whose Fenix variable is unverified are marked in A32xVariables.h.
 */
std::vector<domain::FlowDefinition> pilotMonitoringFlows();

/** The cockpit preparation at the start of the preflight */
std::vector<domain::PreflightEvent> preflightSchedule();

}  // namespace vc::a32x
