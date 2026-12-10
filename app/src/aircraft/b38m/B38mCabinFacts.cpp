#include "B38mCabinFacts.h"

#include "B38mControls.h"
#include "B38mVariables.h"
#include "flows/B38mFlows.h"

namespace vc::b38m {

app::crew::CabinSnapshot B38mCabinFacts::read(const domain::SopContext& context) const {
    const auto& aircraft = context.aircraft;
    app::crew::CabinSnapshot facts;
    facts.cockpitPreparationDone = context.crew.isFlowDone(flow::PedestalPreflight);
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
