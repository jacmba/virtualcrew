#pragma once

#include "domain/Autoflight.h"
#include "domain/VariableReader.h"

namespace vc::a32x {

/**
 * The orders of the pilot flying on the FCU of the Fenix A320, as gestures of the pilot monitoring. The rotary knobs
 * (encoders, E_FCU_*) are stepped from the value the FCU shows (N_FCU_*), at most ENCODER_CHUNK counts per write, the
 * writes GESTURE_STEP_MS apart; push and pull are the counters S_FCU_* going down and up:
 *  - altitude: E_FCU_ALTITUDE, 100 ft per count at the 100 scale and 1000 ft at the 1000 scale. A change of 1000 ft or
 *    more is made with the switch at 1000 for the thousands and at 100 for the rest, the switch put back as it was
 *    (the switch is not touched when it cannot be read; the altitude is dialled in hundreds);
 *  - heading: E_FCU_HEADING by the short way round, then the knob PULLED (selected heading), as the PM does. With the
 *    window dashed (managed) it starts from the compass heading;
 *  - speed: E_FCU_SPEED, then the knob pulled (selected speed); the SPD/MACH button first when the window is in Mach;
 *  - Mach: the SPD/MACH button first when the window is in IAS, E_FCU_SPEED in hundredths, the knob pulled. Starts from
 *    the Mach number flown when the window changes or shows dashes;
 *  - vertical speed: E_FCU_VS in hundreds, then the knob pulled (V/S mode); from the vertical speed flown if dashed;
 *  - modes: managed = push, selected = pull, open climb / open descent = pull of the ALT knob, EXPED, LOC, APPR, AP1,
 *    AP2 (and "autopilot", the first one not engaged), A/THR. An autopilot that is already as ordered is left alone;
 *    the Boeing modes (LNAV, VNAV, LVL CHG) are rejected, HDG SEL is "selected heading", V/S is the pull of the V/S knob.
 * `correction`: the order was executed before: only values that are still wrong are dialled, and a knob is pulled again
 * only if its window still shows managed; buttons are not pressed a second time.
 * Only S_FCU_AP1 and E_FCU_SPEED were seen to work in the simulator: the rest is unverified (see A32xVariables.h).
 */
[[nodiscard]] domain::AutoflightPlan planAutoflight(const domain::AutoflightOrder& order,
                                                    const domain::VariableReader& aircraft, bool correction);

/** Counts of an encoder written at once */
inline constexpr int ENCODER_CHUNK = 10;

}  // namespace vc::a32x
