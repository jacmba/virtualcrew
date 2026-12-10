#include "CabinControls.h"

namespace vc::app::crew {

using domain::CockpitAction;
using domain::CockpitActions;

CockpitActions closeDoors() {
    // [0] door index + 1, 0 = all of them; [1] skip the animation (0 = play it)
    return {CockpitAction::keyEvent("CLOSE_AIRCRAFT_DOORS", 0.0, 0.0)};
}

CockpitActions removeJetway() {
    return {CockpitAction::keyEvent("TOGGLE_JETWAY")};
}

}  // namespace vc::app::crew
