#pragma once

#include <optional>
#include <string_view>

#include "domain/CockpitAction.h"
#include "domain/VariableReader.h"

namespace vc::a32x {

/**
 * Cockpit controls of the Fenix A320 family operated by the pilot monitoring: position switches are written with their
 * target value, momentary push buttons are press counters (current value + 1, see CockpitAction::stepVariable).
 */
namespace controls {

/** A position switch or selector to a value */
domain::Gestures set(std::string_view variable, int position);
/** One press of a momentary push button (counter + 1) */
domain::Gestures press(std::string_view variable);

/** Gear lever: the L-var S_MIP_GEAR, 0 UP / 1 DOWN (unverified in the simulator) */
domain::Gestures gearUp();
domain::Gestures gearDown();
/** Flaps lever to a position of flaps:: (UP, 1, 2, 3, FULL) */
domain::Gestures flaps(int position);
/** Ground spoilers: armed (true) or retracted (false) */
domain::Gestures speedbrakeArm(bool armed);
domain::Gestures speedbrakeRetract();

domain::Gestures beacon(bool on);
domain::Gestures strobe(int position);
domain::Gestures wingLights(bool on);
domain::Gestures runwayTurnoff(bool on);
domain::Gestures landingLights(bool on);
/** Landing lights switches to RETRACT (as in "landing lights retract") */
domain::Gestures landingLightsRetract();
domain::Gestures noseLight(int position);
domain::Gestures signs(bool on);
domain::Gestures irsNav();
domain::Gestures irsOff();
domain::Gestures batteries(bool on);
/** ENG MODE selector to NORM */
domain::Gestures engineModeNormal();
/** APU: master ON, then the START pushbutton (the start is pressed after the master has taken effect) */
domain::Gestures apuStart();
domain::Gestures apuMaster(bool on);
domain::Gestures apuBleed(bool on);
/** TCAS mode of the transponder panel: 0 STBY, 1 TA, 2 TA/RA (unverified order) */
domain::Gestures tcasMode(int mode);
domain::Gestures predictiveWindshear(bool on);
domain::Gestures fuelPumps(bool on);
domain::Gestures packs(bool on);
/** Autobrake pushbutton: 0 LO, 1 MED, 2 MAX */
domain::Gestures autobrake(int level);
/** T.O. CONFIG test: the T.O. CONFIG button of the ECAM */
domain::Gestures takeoffConfigTest();

}  // namespace controls

/** Value of the TCAS mode selector */
namespace tcas {
inline constexpr int Standby = 0;
inline constexpr int TraOnly = 1;
inline constexpr int TaRa = 2;
}  // namespace tcas

/** What the SOP reads of the aircraft */
namespace state {

/** The Fenix has finished loading (its aircraft type is configured, 1..4) */
bool fenixReady(const domain::VariableReader& aircraft);
bool onGround(const domain::VariableReader& aircraft);
bool airborne(const domain::VariableReader& aircraft);
double ias(const domain::VariableReader& aircraft);
double groundSpeed(const domain::VariableReader& aircraft);
double value(const domain::VariableReader& aircraft, std::string_view name);
/** Lever position of the Fenix: 0 UP .. 4 FULL */
int flapsPosition(const domain::VariableReader& aircraft);
bool gearDown(const domain::VariableReader& aircraft);
bool parkingBrakeSet(const domain::VariableReader& aircraft);
bool engineRunning(const domain::VariableReader& aircraft, int engine);
bool bothEnginesRunning(const domain::VariableReader& aircraft);
bool enginesShutDown(const domain::VariableReader& aircraft);
/** An engine is being started: master ON and not yet running */
bool starting(const domain::VariableReader& aircraft);
/** Both thrust levers at FLX/MCT or beyond (takeoff or go-around thrust) */
bool takeoffThrust(const domain::VariableReader& aircraft);
/** Both thrust levers at the TOGA detent (5; the FLX/MCT detent is 4) */
bool takeoffThrustToga(const domain::VariableReader& aircraft);
/** Both thrust levers below the IDLE detent (reverse thrust selected) */
bool thrustLeversReverse(const domain::VariableReader& aircraft);
/** Both thrust levers at idle or below */
bool thrustLeversIdle(const domain::VariableReader& aircraft);
/** Both reversers deployed (stock simvar, unverified) */
bool reversersDeployed(const domain::VariableReader& aircraft);
/** The spoilers are out: stock spoiler position (unverified) or the speed brake handle beyond RET */
bool spoilersDeployed(const domain::VariableReader& aircraft);
/** The ground spoilers are armed (A_FC_SPEEDBRAKE at ARMED) */
bool groundSpoilersArmed(const domain::VariableReader& aircraft);
/** Both engines running and stable: N2 at idle */
bool enginesStable(const domain::VariableReader& aircraft);
/** A switch reads on (not NaN, above 0.5) */
bool switchedOn(const domain::VariableReader& aircraft, std::string_view name);
bool signsOn(const domain::VariableReader& aircraft);
bool irsNav(const domain::VariableReader& aircraft);
bool engineModeNormal(const domain::VariableReader& aircraft);
/** TCAS mode selector (0 STBY, 1 TA, 2 TA/RA), -1 if unknown */
int tcasMode(const domain::VariableReader& aircraft);
/** The autobrake selected, read from its lamps: 0 none, 1 LO, 2 MED, 3 MAX */
int autobrakeLevel(const domain::VariableReader& aircraft);

/** Takeoff speeds: the briefed value first, then the MCDU's (N_MISC_PERF_TO_*); nullopt if unknown */
std::optional<double> v1(const domain::VariableReader& aircraft);
std::optional<double> vr(const domain::VariableReader& aircraft);
std::optional<double> v2(const domain::VariableReader& aircraft);
/** Briefed takeoff configuration as the flaps lever position (1 = CONF 1+F, 2, 3), nullopt if not briefed */
std::optional<int> briefedTakeoffConf(const domain::VariableReader& aircraft);
/** Briefed landing configuration as the flaps lever position: 3 or 4 (FULL, the default) */
int briefedLandingConf(const domain::VariableReader& aircraft);
/** Briefed landing autobrake: 1 LO, 2 MED, 3 MAX, 0 if not briefed */
int briefedAutobrake(const domain::VariableReader& aircraft);
/** Packs OFF for the takeoff as briefed */
bool briefedPacksOff(const domain::VariableReader& aircraft);
bool lastFlight(const domain::VariableReader& aircraft);
/** SSR policy of the module option: IVAO (TA/RA at the line-up, STBY after landing), otherwise VATSIM */
bool ssrPolicyIvao(const domain::VariableReader& aircraft);
/** Master warning or caution lit */
bool masterLampLit(const domain::VariableReader& aircraft);

}  // namespace state

}  // namespace vc::a32x
