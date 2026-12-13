#pragma once

#include <string>
#include <vector>

#include "domain/Sop.h"

namespace vc::a32x {

/** Identifiers of the flows of the pilot monitoring */
namespace flow {

inline const std::string CockpitPreparation = "cockpitPreparationFlow";
/** Before start, when the captain switches the BEACON on: the transponder and ALT RPTG of the SSR policy (VATSIM) */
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
/** On request of the pilot flying ("Taxi lights off") once the after landing checklist is done: nose and runway turnoff lights off */
inline const std::string TaxiLightsOff = "taxiLightsOffFlow";
/** Parking brake set: APU BLEED on (when the APU is available) */
inline const std::string ParkingApuBleed = "parkingApuBleedFlow";
/** After the captain has shut the engines down and switched the beacon off: fuel pumps off, signs, transponder */
inline const std::string Shutdown = "shutdownFlow";
inline const std::string Secure = "secureFlow";

}  // namespace flow

/** Duration of the cockpit preparation of the A32X (30 minutes, like the 737: the shared cabin and dispatcher times are 1:1) */
inline constexpr domain::TimeMs PREFLIGHT_DURATION_MS = 30 * 60 * 1000;

/**
 * Flows of the pilot monitoring, Airbus A320 family normal procedures (the user's notes, section "A320 normal procedures").
 * The items of the pilot flying (engine master and mode switches for the start, flight controls, thrust levers,
 * parking brake) are left to the user. Controls whose Fenix variable is unverified are marked in A32xVariables.h.
 */
std::vector<domain::FlowDefinition> pilotMonitoringFlows();

/** The cockpit preparation at the start of the preflight */
std::vector<domain::PreflightEvent> preflightSchedule();

}  // namespace vc::a32x
