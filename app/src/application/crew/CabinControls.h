#pragma once

#include "domain/CockpitAction.h"

namespace vc::app::crew {

/**
 * Closes every door and exit of the aircraft (key event CLOSE_AIRCRAFT_DOORS: door 0 is all of them, with the
 * animation). It only closes, it never opens a door.
 */
domain::CockpitActions closeDoors();

/**
 * Sends the jetway away (key event TOGGLE_JETWAY). It is a toggle: the simulator exposes no state of the jetway, so the
 * caller only sends it when a jetway is likely to be attached.
 */
domain::CockpitActions removeJetway();

}  // namespace vc::app::crew
