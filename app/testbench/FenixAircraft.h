#pragma once

namespace vc::testbench {

class SimulatedAircraft;

/**
 * Sets the simulated aircraft as a parked, cold and dark Fenix A320 (CFM) on the ramp, loaded (fuel, payload, load
 * sheet data): batteries, ADIRS, APU, lights and signs off, ENG MODE at NORM, gear down, flaps up, speedbrake retracted.
 * The Fenix L-vars hold the position meanings of aircraft/a32x/A32xVariables.h. The timeline and the interactive
 * testbench (--aircraft a32x) start from it.
 */
void initializeParkedFenix(SimulatedAircraft& simulator);

}  // namespace vc::testbench
