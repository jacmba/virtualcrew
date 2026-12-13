#include "B38mCabinFacts.h"

#include "B38mControls.h"
#include "B38mVariables.h"
#include "flows/B38mFlows.h"

namespace vc::b38m {

namespace {

/** The doors are armed when less than this is left of the preparation countdown, in milliseconds */
constexpr domain::TimeMs DOORS_LAST_MS = 60 * 1000;

}  // namespace

app::crew::CabinSnapshot B38mCabinFacts::read(const domain::SopContext& context) const {
    const auto& aircraft = context.aircraft;
    app::crew::CabinSnapshot facts;
    // the preflight flows done AND the end of the preparation countdown near: the doors are closed and armed in the last
    // minute of the preflight, not as soon as the flows are done
    facts.cockpitPreparationDone = context.crew.isFlowDone(flow::PedestalPreflight) &&
                                   context.crew.preflightRemainingMs() <= DOORS_LAST_MS;
    facts.anyDoorOpen = state::anyDoorOpen(aircraft);
    facts.night = state::night(aircraft);
    facts.altitude = aircraft.read(var::IndicatedAltitude);
    facts.verticalSpeed = aircraft.read(var::VerticalSpeed);
    facts.groundSpeed = aircraft.read(var::GroundSpeed);
    facts.gearDown = state::gearDown(aircraft);
    facts.flapsUp = state::flapsIndex(aircraft) == 0;
    return facts;
}

}  // namespace vc::b38m
