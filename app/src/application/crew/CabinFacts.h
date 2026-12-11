#pragma once

#include <limits>

#include "domain/Sop.h"

namespace vc::app::crew {

/**
 * What the flight attendant needs to know about the aircraft at one tick. Each aircraft module fills it from its own
 * variables (CabinFacts::read); the shared CabinMonitor decides everything else (timings, dialogue). A number the
 * aircraft cannot tell is NaN.
 */
struct CabinSnapshot {
    /** The cockpit preparation is done (737: the pedestal preflight flow; the cabin crew then closes the doors) */
    bool cockpitPreparationDone = false;
    /** At least one door or exit is open, even partly */
    bool anyDoorOpen = false;
    /** Dusk or night: the cabin lights are dimmed for the start */
    bool night = false;
    /** Indicated altitude in feet */
    double altitude = std::numeric_limits<double>::quiet_NaN();
    /** Vertical speed in feet per minute */
    double verticalSpeed = std::numeric_limits<double>::quiet_NaN();
    /** Ground speed in knots */
    double groundSpeed = std::numeric_limits<double>::quiet_NaN();
    /** Landing gear down (handle) */
    bool gearDown = false;
    /** Flaps retracted (handle at UP) */
    bool flapsUp = true;
};

/** What the flight attendant reports to the aircraft: the cabin is secure for a takeoff or a landing, the flight went on */
enum class CabinEvent {
    /** "Cabin secure" for the takeoff (taxiing or at the holding point) */
    SecureForTakeoff,
    /** The first officer told the cabin crew about the landing: the cabin is secure for it */
    SecureForLanding,
    /** The aircraft took off: the report of the takeoff is over */
    TakeoffDone,
    /** The aircraft landed: the report of the landing is over */
    Landed,
};

/**
 * The facts of the aircraft for the shared flight attendant (see CabinMonitor). The phase of the flight, the preflight
 * time and the session settings come from the crew and the shared variables, not from here. The cockpit actions
 * (closing the doors, sending the jetway away) are standard key events, see CabinControls.h.
 */
class CabinFacts {
public:
    virtual ~CabinFacts() = default;

    [[nodiscard]] virtual CabinSnapshot read(const domain::SopContext& context) const = 0;

    /**
     * The flight attendant reached a point of the flight the aircraft may show on its own cabin panel. Nothing by default
     * (the 737 has no panel); the A32X sets and resets CABIN READY on the FAP of the Fenix.
     */
    virtual void onCabinEvent(CabinEvent event) const { (void)event; }
};

}  // namespace vc::app::crew
