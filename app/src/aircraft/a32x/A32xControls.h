#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "A32xVariables.h"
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
/**
 * One click of a pushbutton of the MIP or the ECAM: the Fenix counts the press and the release, so a click is the counter
 * + 1 then + 2 (one gesture, GESTURE_STEP_MS apart). With the aircraft given, a counter that is odd (a click in progress)
 * is only stepped once.
 */
domain::Gestures click(std::string_view variable);
domain::Gestures click(std::string_view variable, const domain::VariableReader& aircraft);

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
/** NO SMOKING selector to AUTO (unverified order) */
domain::Gestures noSmokingAuto();
/** The chime to the cabin crew before takeoff: one click of the CALLS ALL pushbutton */
domain::Gestures cabinChime();
/** NO SMOKING selector to OFF */
domain::Gestures noSmokingOff();
domain::Gestures irsNav();
domain::Gestures irsOff();
domain::Gestures batteries(bool on);
/** ENG MODE selector to NORM */
domain::Gestures engineModeNormal();
/**
 * The APU START pushbutton: a click (press and release) after APU_START_WAIT_MS, the time the APU needs after the master for
 * its flap and its start (the master is a separate control, apuMaster(true), switched on before)
 */
domain::Gestures apuStartClick();
/** Time to wait after the APU MASTER before pressing START, in milliseconds */
inline constexpr int APU_START_WAIT_MS = 20000;
domain::Gestures apuMaster(bool on);
/** The APU master ON, then START: the click comes APU_START_WAIT_MS after the master (one gesture sequence) */
domain::Gestures apuMasterAndStart();
/**
 * Switches off the pushbuttons of an EFIS control panel (FD, LS, CSTR...) that are lit: one click (press and release) of each
 * button whose lamp reads on, in the order of the list; nothing for a button already off or a lamp that cannot be read
 */
domain::Gestures efisButtonsOff(const domain::VariableReader& aircraft, std::span<const var::EfisButton> buttons);
/** The opposite: one click of each button whose lamp reads off; nothing for a button already on or a lamp that cannot be read */
domain::Gestures efisButtonsOn(const domain::VariableReader& aircraft, std::span<const var::EfisButton> buttons);
/** The ADF/VOR selectors of the two EFIS to OFF, those not OFF already */
domain::Gestures efisNavSelectorsOff(const domain::VariableReader& aircraft);
/** EXT PWR pushbutton: one press (connects the ground power when it is available, disconnects it when it is on) */
domain::Gestures extPwrPress();
domain::Gestures apuBleed(bool on);
/** ENG 1 and ENG 2 ANTI ICE pushbuttons (unverified variables, see A32xVariables.h) */
domain::Gestures engineAntiIce(bool on);
/** WING ANTI ICE pushbutton (unverified variable) */
domain::Gestures wingAntiIce(bool on);
/** TCAS mode of the transponder panel: 0 STBY, 1 TA, 2 TA/RA (unverified order) */
domain::Gestures tcasMode(int mode);
domain::Gestures predictiveWindshear(bool on);
/** All the fuel pumps off (shutdown flow only: the first officer never switches them on, they are the captain's) */
domain::Gestures fuelPumpsOff();
/** Yellow electric hydraulic pump pushbutton (unverified variable) */
domain::Gestures yellowElecPump(bool on);
domain::Gestures packs(bool on);
/** Autobrake pushbutton: 0 LO, 1 MED, 2 MAX */
domain::Gestures autobrake(int level);
domain::Gestures autobrake(int level, const domain::VariableReader& aircraft);
/** GPWS TERRAIN ON ND of the first officer */
domain::Gestures terrainOnNd(const domain::VariableReader& aircraft);
/** XPDR operation selector: position::XpdrStandby, XpdrAuto, XpdrOn */
domain::Gestures xpdrOperation(int position);
domain::Gestures xpdrAltReporting(bool on);
/** Weather radar: SYS selector (position::RadarSys1, RadarOff), MULTISCAN AUTO, GCS AUTO */
domain::Gestures weatherRadarSys(int position);
domain::Gestures weatherRadarPredictiveWindshear(bool on);
domain::Gestures weatherRadarMultiscan(bool automatic);
domain::Gestures weatherRadarGcsAuto();
/** STD (pull) or QNH (push) on the EFIS of the first officer (`firstOfficer`) or the captain: counter + 1 / - 1 */
domain::Gestures baroStandard(bool firstOfficer);
domain::Gestures baroQnh(bool firstOfficer);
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
/** Brake pedals as a fraction of their travel, 0..1: the larger of the stock position and the Fenix input; nullopt if neither is readable */
std::optional<double> brakeLeft(const domain::VariableReader& aircraft);
std::optional<double> brakeRight(const domain::VariableReader& aircraft);
/** The APU is available (its START AVAIL lamp is lit; the master when the lamp is unknown) */
bool apuAvailable(const domain::VariableReader& aircraft);
/** Anti-ice: the engines (both) and the wing */
bool engineAntiIceOn(const domain::VariableReader& aircraft);
bool wingAntiIceOn(const domain::VariableReader& aircraft);
/** The wing tanks agree within the tolerance of the SOP for the fuel on board; nullopt if the tanks are not readable */
std::optional<bool> fuelBalanced(const domain::VariableReader& aircraft);
/** The weather radar is on (SYS not OFF) */
bool weatherRadarOn(const domain::VariableReader& aircraft);
/** Predictive windshear in AUTO */
bool predictiveWindshearOn(const domain::VariableReader& aircraft);
/** All the fuel pumps are off (a pump that cannot be read counts as off) */
bool fuelPumpsOff(const domain::VariableReader& aircraft);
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
/** A switch or lamp that reads off (one that cannot be read is neither on nor off) */
bool switchedOff(const domain::VariableReader& aircraft, std::string_view name);
/** At least one of the EFIS pushbuttons has its lamp on */
bool anyEfisButtonOn(const domain::VariableReader& aircraft, std::span<const var::EfisButton> buttons);
/** Whether a lamp of the list reads off (a lamp that cannot be read does not count) */
bool anyEfisButtonOff(const domain::VariableReader& aircraft, std::span<const var::EfisButton> buttons);
/** An ADF/VOR selector of an EFIS is known and not at OFF */
bool efisNavSelectorOn(const domain::VariableReader& aircraft);
bool signsOn(const domain::VariableReader& aircraft);
/** The NO SMOKING selector is at AUTO (unverified order) */
bool noSmokingAuto(const domain::VariableReader& aircraft);
/** The NO SMOKING selector is at OFF (unverified order) */
bool noSmokingOff(const domain::VariableReader& aircraft);
/** Ground power connected (AVAIL lamp on) and not yet supplying the aircraft (ON lamp off): the EXT PWR button connects it */
bool extPwrAvailable(const domain::VariableReader& aircraft);
bool irsNav(const domain::VariableReader& aircraft);
bool engineModeNormal(const domain::VariableReader& aircraft);
/** TCAS mode selector (0 STBY, 1 TA, 2 TA/RA), -1 if unknown */
int tcasMode(const domain::VariableReader& aircraft);
/** The autobrake selected, read from its lamps: 0 none, 1 LO, 2 MED, 3 MAX */
int autobrakeLevel(const domain::VariableReader& aircraft);
/** The GPWS TERRAIN ON ND lamp of the first officer is lit */
bool terrainOnNdLit(const domain::VariableReader& aircraft);
/** XPDR operation selector (position::XpdrStandby..XpdrOn), -1 if unknown */
int xpdrOperation(const domain::VariableReader& aircraft);
/** ALT RPTG reads on */
bool xpdrAltReportingOn(const domain::VariableReader& aircraft);
/** Weather radar SYS selector (position::RadarSys1, RadarOff, RadarSys2), -1 if unknown */
int weatherRadarSys(const domain::VariableReader& aircraft);
/** Dusk or night (E:TIME OF DAY 2 or 3) */
bool night(const domain::VariableReader& aircraft);
/** The baro of an EFIS is in QNH (true), in STD (false), nullopt if the lamp is unknown (the captain's lamp is the fallback) */
std::optional<bool> baroInQnh(const domain::VariableReader& aircraft, bool firstOfficer);
/** The QNH setting of the baro as pilots read it: hPa as an integer, or inHg (inches true, value as digits "2992") */
struct BaroReadout {
    bool inches = false;
    /** The digits said: "1013" or "2992" */
    std::string digits;
};
std::optional<BaroReadout> baroReadout(const domain::VariableReader& aircraft, bool firstOfficer);
/** Transition altitude of the departure briefing in feet (18000 if not briefed) */
double transitionAltitude(const domain::VariableReader& aircraft);
/** Transition level of the arrival briefing as feet (FL x 100); derived from the transition altitude if not briefed */
double transitionLevelFeet(const domain::VariableReader& aircraft);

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
/** Briefed landing minimum in feet, nullopt if not briefed */
std::optional<double> briefedMinimums(const domain::VariableReader& aircraft);
/** Packs OFF for the takeoff as briefed */
bool briefedPacksOff(const domain::VariableReader& aircraft);
/** Anti-ice after start as briefed, antiIce::Off if not briefed */
int briefedAntiIce(const domain::VariableReader& aircraft);
bool lastFlight(const domain::VariableReader& aircraft);
/** SSR policy of the module option: IVAO (transponder ON at the line-up, STBY after landing), otherwise VATSIM */
bool ssrPolicyIvao(const domain::VariableReader& aircraft);
/** Master warning or caution lit */
bool masterLampLit(const domain::VariableReader& aircraft);

}  // namespace state

}  // namespace vc::a32x
