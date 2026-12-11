#include "A32xCabinFacts.h"

#include "A32xControls.h"
#include "A32xVariables.h"
#include "flows/A32xFlows.h"

namespace vc::a32x {

namespace {

/** The doors are armed when less than this is left of the cockpit preparation countdown, in milliseconds */
constexpr domain::TimeMs DOORS_LAST_MS = 60 * 1000;

}  // namespace

app::crew::CabinSnapshot A32xCabinFacts::read(const domain::SopContext& context) const {
    const auto& aircraft = context.aircraft;
    app::crew::CabinSnapshot facts;
    // "cockpit preparation done" = the flow of the pilot monitoring is done (it takes under a minute) AND the end of the
    // preparation countdown is near: the doors are closed and armed at the end of the preflight, not after the flow
    facts.cockpitPreparationDone = context.crew.isFlowDone(flow::CockpitPreparation) &&
                                   context.crew.preflightRemainingMs() <= DOORS_LAST_MS;
    // TODO(a32x): the doors of the Fenix are not verified (the stock door variables may not follow them)
    facts.anyDoorOpen = false;
    facts.night = state::night(aircraft);
    facts.altitude = aircraft.read(var::IndicatedAltitude);
    facts.verticalSpeed = aircraft.read(var::VerticalSpeed);
    facts.groundSpeed = aircraft.read(var::GroundSpeed);
    facts.gearDown = state::gearDown(aircraft);
    facts.flapsUp = state::flapsPosition(aircraft) == flaps::Up;
    return facts;
}

void A32xCabinFacts::onCabinEvent(app::crew::CabinEvent event) const {
    if (!panel_) {
        return;
    }
    using Event = app::crew::CabinEvent;
    panel_->setCabinReady(event == Event::SecureForTakeoff || event == Event::SecureForLanding);
}

}  // namespace vc::a32x
