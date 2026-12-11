#pragma once

#include "domain/Autoflight.h"
#include "domain/VariableReader.h"

namespace vc::b38m {

/**
 * The orders of the pilot flying on the MCP of the Asobo 737 MAX 8, as gestures of the pilot monitoring:
 *  - altitude: the altitude selector (B:FCC_ALTITUDE_SEL, in use by the SOP), feet;
 *  - heading: the heading bug (HEADING_BUG_SET, in use by the SOP); the order only sets the bug, HDG SEL is another order;
 *  - speed: the speed selector (B:FCC_SPEED_SEL) in knots, the IAS/MACH changeover pushed first when the display is in
 *    Mach; Mach: the changeover pushed when the display is in IAS, then the selector with the Mach number times 100
 *    (.60 to .82, the range of the selector); the state of the display is read from the local variable of the
 *    behaviour: when it cannot be read the Mach order is rejected;
 *  - vertical speed: the selector (B:FCC_VERTICAL_SPEED_SEL, -7900 to +6000) and the V/S button;
 *  - modes: LNAV, VNAV, LVL CHG, HDG SEL (also "selected heading"), V/S, APP, VOR/LOC, CMD A (with the DISENGAGE bar up),
 *    A/P disengage, A/T arm. The Airbus modes (managed/selected/open/expedite, AP1/AP2) are rejected.
 * `correction`: the order was executed before, only the values are set again (the buttons are not pushed a second time).
 * The input events other than the ones in use by the SOP are unverified in the simulator (see B38mVariables.h).
 */
[[nodiscard]] domain::AutoflightPlan planAutoflight(const domain::AutoflightOrder& order,
                                                    const domain::VariableReader& aircraft, bool correction);

}  // namespace vc::b38m
