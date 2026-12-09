#pragma once

#include <string>
#include <vector>

#include "domain/Sop.h"

namespace vc::b38m {

/** Identifiers of the flows of the pilot monitoring */
namespace flow {

inline const std::string PreliminaryPreflight = "preliminaryPreflight";
inline const std::string ExteriorInspectionOut = "exteriorInspectionOut";
inline const std::string ExteriorInspectionBack = "exteriorInspectionBack";
inline const std::string OverheadPreflight = "overheadPreflight";
inline const std::string ForwardPanelPreflight = "forwardPanelPreflight";
inline const std::string PedestalPreflight = "pedestalPreflight";
inline const std::string BeforeStart = "beforeStartFlow";
inline const std::string BeforeTaxi = "beforeTaxiFlow";
/** On request of the pilot flying ("Clear on the left"): runway turnoff and taxi lights on, "Clear on the right" */
inline const std::string TaxiLights = "taxiLightsFlow";
inline const std::string LineUp = "lineUpFlow";
/** Gear up: runway turnoff, taxi and wheel well lights off */
inline const std::string GearUpLights = "gearUpLightsFlow";
/** Gear down on the approach: runway turnoff and taxi lights on, wheel well lights on at night */
inline const std::string GearDownLights = "gearDownLightsFlow";
/** Gear down on the approach: engine start switches to CONT */
inline const std::string FinalApproach = "finalApproachFlow";
inline const std::string AfterTakeoff = "afterTakeoffFlow";
inline const std::string ClimbTenThousand = "climbTenThousandFlow";
inline const std::string DescentPreparation = "descentPreparationFlow";
inline const std::string DescentTenThousand = "descentTenThousandFlow";
inline const std::string AfterLanding = "afterLandingFlow";
inline const std::string Shutdown = "shutdownFlow";
/** On request of the pilot flying once clear of the runway: runway turnoff and taxi lights off */
inline const std::string TaxiLightsOff = "taxiLightsOffFlow";
inline const std::string Secure = "secureFlow";
/** Packs OFF for the takeoff: back to AUTO after the gear up lights, "packs on" */
inline const std::string PacksOn = "packsOnFlow";
/** In flight, center tank empty: the center fuel pumps off */
inline const std::string CenterFuelPumpsOff = "centerFuelPumpsOffFlow";
/** Parking brake set with the engines running: APU generators and bleed on, engine bleeds off */
inline const std::string ParkingArrival = "parkingArrivalFlow";

}  // namespace flow

/** Duration of the preflight of the 737 MAX: cockpit preparation and exterior inspection */
inline constexpr domain::TimeMs PREFLIGHT_DURATION_MS = 30 * 60 * 1000;

/**
 * Flows of the pilot monitoring (the first officer when the user is the captain), Boeing 737 MAX FCOM normal
 * procedures. The items of the captain are left to the user. Controls not yet mapped for the Asobo 737 are verified
 * only: they take the time of the crew member without acting.
 */
std::vector<domain::FlowDefinition> pilotMonitoringFlows();

/** Preflight flows of the first officer in the 30 minutes of the cockpit preparation */
std::vector<domain::PreflightEvent> preflightSchedule();

}  // namespace vc::b38m
