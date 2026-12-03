#pragma once

#include <initializer_list>
#include <optional>
#include <string_view>

#include "domain/CockpitAction.h"
#include "domain/CrewTypes.h"
#include "domain/VariableReader.h"

namespace vc::b38m {

/**
 * Cockpit controls operated by the pilot monitoring, composed of simulator primitives: standard key events for the
 * gear and the flaps, input events of the Asobo 737 MAX for the switches of the cockpit. A control which takes several
 * movements of the hand returns one gesture per movement (a switch each); a guard opened, the switch moved and the guard
 * closed is a single gesture.
 */
namespace controls {

domain::Gestures gearUp();
domain::Gestures gearDown();
/** Flaps handle to a position, index 0 (UP) to 8 (40) */
domain::Gestures flaps(int index);

/** ON/OFF switches driven by input events (inverted: 0 ON, 1 OFF), e.g. switches({var::ProbeHeatA}, true) */
domain::Gestures switches(std::initializer_list<std::string_view> variables, bool on);
/** A selector driven by an input event to a position */
domain::Gestures selector(std::string_view variable, int position);

domain::Gestures speedbrakeArm(bool armed);
domain::Gestures landingLights(bool on);
domain::Gestures taxiLight(bool on);
domain::Gestures wingLights(bool on);
domain::Gestures wheelWellLights(bool on);
/** Position light switch to a position of positionLight:: (STROBE & STEADY: the strobes on) */
domain::Gestures positionLight(int position);
/** Both runway turnoff lights */
domain::Gestures runwayTurnoffLights(bool on);
/** Probe heat A and B */
domain::Gestures probeHeat(bool on);
/** The four window heat switches */
domain::Gestures windowHeat(bool on);
domain::Gestures engineHydraulicPumps(bool on);
domain::Gestures electricHydraulicPumps(bool on);
/** Battery switch, opening and closing its guard */
domain::Gestures battery(bool on);
/**
 * Emergency exit lights switch to a position of exitLights::, opening its guard: the guard is closed again at ARMED
 * (the closed guard holds the switch there), left open otherwise
 */
domain::Gestures emergencyExitLights(int position);
/** Ground power switch to ON (it returns to neutral) */
domain::Gestures groundPowerOn();
/** CAB/UTIL and IFE/PASS SEATS */
domain::Gestures cabinPower(bool on);
/** Both engine start switches to a position of ignition:: */
domain::Gestures engineStartSwitches(int position);
/** Engine and wing anti-ice for a setting of antiIce:: */
domain::Gestures antiIce(int setting);
/** Both IRS mode selectors to a position of irs:: */
domain::Gestures irs(int position);
/** FLT ALT and LAND ALT of the pressurization panel, in feet */
domain::Gestures pressurization(int flightAltitude, int landingAltitude);
/** APU switch to START (spring-loaded to ON) */
domain::Gestures apuStart();
domain::Gestures apuOff();
/** Autobrake selector to a position of autobrake:: */
domain::Gestures autobrake(int position);
/** Transponder TA/RA (mode ON, TCAS TA/RA) or standby (mode STBY, TCAS XPNDR) */
domain::Gestures transponderTaRa(bool on);
/** Transponder panel of the preflight: STBY, TCAS display N, TA/RA */
domain::Gestures transponderPreflight();
/** Altitude selected on the MCP, in feet */
domain::CockpitActions mcpAltitude(int feet);
/** Heading bug of the MCP, in degrees */
domain::CockpitActions headingBug(int degrees);
/** Both altimeters (captain and first officer) to a setting in hectopascals */
domain::Gestures altimeters(double hectopascals);
/** LEGS key of the CDU of a seat */
domain::CockpitActions fmcLegsPage(domain::Seat seat);

}  // namespace controls

/** States of the cockpit as seen by the pilot monitoring */
namespace state {

bool onGround(const domain::VariableReader& aircraft);
bool airborne(const domain::VariableReader& aircraft);
double ias(const domain::VariableReader& aircraft);
int flapsIndex(const domain::VariableReader& aircraft);
bool gearDown(const domain::VariableReader& aircraft);
bool engineRunning(const domain::VariableReader& aircraft, int engine);
bool bothEnginesRunning(const domain::VariableReader& aircraft);
bool enginesShutDown(const domain::VariableReader& aircraft);
bool starting(const domain::VariableReader& aircraft);
/** Both thrust levers forward (takeoff or go-around thrust) */
bool takeoffThrust(const domain::VariableReader& aircraft);
/** A positive value is set, e.g. a V speed of the FMC */
bool hasValue(const domain::VariableReader& aircraft, std::string_view name);
/** The SSR policy of IVAO: TA/RA at the line-up, STBY after landing (VATSIM: before start, at the parking) */
bool ssrPolicyIvao(const domain::VariableReader& aircraft);
/** Initial altitude (feet), runway heading (degrees) and QNH (hPa) of the takeoff briefing, nullopt if not briefed */
std::optional<int> briefedInitialAltitude(const domain::VariableReader& aircraft);
std::optional<int> briefedRunwayHeading(const domain::VariableReader& aircraft);
std::optional<double> briefedQnh(const domain::VariableReader& aircraft);
/** The MCP altitude is the briefed initial altitude (true if not briefed) */
bool mcpAltitudeSet(const domain::VariableReader& aircraft);
/** The heading bug is the heading of the briefed runway (true if not briefed) */
bool headingBugSet(const domain::VariableReader& aircraft);
/** Both altimeters show the briefed QNH (true if not briefed) */
bool altimetersSet(const domain::VariableReader& aircraft);
/** Last flight of the day as briefed in the approach briefing: the aircraft is secured only then */
bool lastFlight(const domain::VariableReader& aircraft);
/** Flaps index for the takeoff as briefed (5 by default) */
int briefedTakeoffFlaps(const domain::VariableReader& aircraft);
/** Flaps index for the landing as briefed (30 by default) */
int briefedLandingFlaps(const domain::VariableReader& aircraft);
/** All the ON/OFF switches are on (0), or all off (1); false if unknown */
bool switchesOn(const domain::VariableReader& aircraft, std::initializer_list<std::string_view> variables);
bool switchesOff(const domain::VariableReader& aircraft, std::initializer_list<std::string_view> variables);
/** Position of a selector, -1 if unknown */
int selector(const domain::VariableReader& aircraft, std::string_view variable);
/** Position of the position light switch, -1 if unknown */
int positionLight(const domain::VariableReader& aircraft);
bool taxiLightOn(const domain::VariableReader& aircraft);
bool probeHeatOn(const domain::VariableReader& aircraft);
bool probeHeatOff(const domain::VariableReader& aircraft);
bool windowHeatOn(const domain::VariableReader& aircraft);
bool windowHeatOff(const domain::VariableReader& aircraft);
/** Both IRS mode selectors at a position of irs:: */
bool irsAt(const domain::VariableReader& aircraft, int position);
bool batteryOn(const domain::VariableReader& aircraft);
bool cabinPowerOn(const domain::VariableReader& aircraft);
/** Both engine start switches at a position of ignition:: */
bool engineStartSwitchesAt(const domain::VariableReader& aircraft, int position);
/** Setting of antiIce:: of the engine and wing anti-ice switches, -1 if none matches */
int antiIce(const domain::VariableReader& aircraft);
/** Anti-ice after start as briefed, antiIce::Off by default */
int briefedAntiIce(const domain::VariableReader& aircraft);
/** Transponder mode ON and TA/RA */
bool transponderTaRa(const domain::VariableReader& aircraft);
bool transponderStandby(const domain::VariableReader& aircraft);
/** FLT ALT and LAND ALT of the takeoff briefing, nullopt if not briefed */
std::optional<int> briefedFlightAltitude(const domain::VariableReader& aircraft);
std::optional<int> briefedLandingAltitude(const domain::VariableReader& aircraft);
/** The pressurization panel shows the briefed altitudes (true if not briefed) */
bool pressurizationSet(const domain::VariableReader& aircraft);
/** Both fixed landing lights are on */
bool landingLightsOn(const domain::VariableReader& aircraft);
/** APU running (or starting): its switch is not OFF */
bool apuOn(const domain::VariableReader& aircraft);
/** Dusk or night (E:TIME OF DAY 2 or 3) */
bool night(const domain::VariableReader& aircraft);
bool wingLightsOn(const domain::VariableReader& aircraft);
bool wheelWellLightsOn(const domain::VariableReader& aircraft);
/** Both runway turnoff lights are on */
bool runwayTurnoffLightsOn(const domain::VariableReader& aircraft);
/** Position of the autobrake selector, -1 if unknown */
int autobrake(const domain::VariableReader& aircraft);
/** Position of the autobrake selector for the landing as briefed (2 by default) */
int briefedLandingAutobrake(const domain::VariableReader& aircraft);

}  // namespace state

}  // namespace vc::b38m
