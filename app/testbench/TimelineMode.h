#pragma once

#include <QString>

namespace vc::testbench {

class SimulatedAircraft;

struct TimelineOptions {
    /** Markdown file written with the timeline */
    QString file;
    bool night = false;
    /** SSR policy of the module: false VATSIM, true IVAO */
    bool ivao = false;
    /** The approach briefing says it is the last flight of the day (the aircraft is secured) */
    bool lastFlight = false;
    /** The setting "Cabin crew" (default on); --no-cabin flies the same flight without it, to compare */
    bool cabinCrew = true;
    /** The setting "Dispatcher (load sheet)" (default on); --no-dispatcher flies the flight without him */
    bool dispatcher = true;
    /** The captain calls one go-around on the short final (gear down) and lands at the second approach */
    bool goAround = false;
    QString voicesDir;
    /** The aircraft module flown: "b38m" (Boeing 737 MAX 8, default) or "a32x" (Fenix A320 family) */
    QString aircraft = QStringLiteral("b38m");
};

/**
 * Timeline mode of the testbench (--timeline): flies a whole flight with the real crew of the 737 MAX on the simulated
 * aircraft and the flight scenario, in simulated time (a manual clock advanced by 100 ms steps), with a scripted captain
 * who behaves like a human (delays before answering the checklists, presses of the primary button when the crew offers
 * it). Writes a Markdown timeline of everything the crew does, to review the flight against the SOP.
 * Returns 0 when the flight reached its end, else 1 (the timeline written so far and the crew status are in the file).
 */
int runTimeline(const TimelineOptions& options);

/**
 * With --aircraft a32x the same flight is flown with the Airbus module on the simulated Fenix A320 (FenixAircraft.h):
 * the scripted pilot flying does the start (ENG MODE, masters), the flight control check with the sidestick and the
 * pedals, the FMA call of the takeoff, the orders of the flight and the disarming of the ground spoilers.
 */

/**
 * Sets the simulated aircraft as a parked, cold and dark 737 MAX on the ramp, loaded (fuel, payload, load sheet
 * data), with every switch in a realistic position (several input events are 0 ON / 1 OFF, and the start switches 0
 * GND): the timeline and the interactive testbench start from it.
 */
void initializeParkedAircraft(SimulatedAircraft& simulator, bool night);

}  // namespace vc::testbench
