#pragma once

#include "domain/CockpitAction.h"
#include "domain/VariableReader.h"

namespace vc::b38m {

/**
 * Cockpit controls operated by the pilot monitoring, composed of simulator primitives. Standard key events and
 * variables for now: the controls of the Asobo 737 MAX driven by input events (transponder, engine start switches,
 * autobrake, ...) are mapped once the input events of the aircraft have been dumped from the simulator.
 */
namespace controls {

domain::CockpitActions gearUp();
domain::CockpitActions gearDown();
/** Flaps handle to a position, index 0 (UP) to 8 (40) */
domain::CockpitActions flaps(int index);
domain::CockpitActions speedbrakeArm(bool armed);
domain::CockpitActions landingLights(bool on);
domain::CockpitActions taxiLight(bool on);
domain::CockpitActions strobeLights(bool on);
domain::CockpitActions probeHeat(bool on);
domain::CockpitActions apuStart();
/** Transponder mode: TA/RA (true) or standby (false) */
domain::CockpitActions transponderTaRa(bool on);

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
/** Flaps index for the takeoff as briefed (5 by default) */
int briefedTakeoffFlaps(const domain::VariableReader& aircraft);
/** Flaps index for the landing as briefed (30 by default) */
int briefedLandingFlaps(const domain::VariableReader& aircraft);

}  // namespace state

}  // namespace vc::b38m
