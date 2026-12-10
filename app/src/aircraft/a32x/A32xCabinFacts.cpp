#include "A32xCabinFacts.h"

#include "A32xControls.h"
#include "A32xVariables.h"
#include "flows/A32xFlows.h"

namespace vc::a32x {

app::crew::CabinSnapshot A32xCabinFacts::read(const domain::SopContext& context) const {
    const auto& aircraft = context.aircraft;
    app::crew::CabinSnapshot facts;
    // "cockpit preparation done" = the cockpit preparation flow of the pilot monitoring is done
    facts.cockpitPreparationDone = context.crew.isFlowDone(flow::CockpitPreparation);
    // TODO(a32x): the doors of the Fenix are not verified (the stock door variables may not follow them)
    facts.anyDoorOpen = false;
    facts.night = false;
    facts.altitude = aircraft.read(var::IndicatedAltitude);
    facts.verticalSpeed = aircraft.read(var::VerticalSpeed);
    facts.groundSpeed = aircraft.read(var::GroundSpeed);
    facts.gearDown = state::gearDown(aircraft);
    facts.flapsUp = state::flapsPosition(aircraft) == flaps::Up;
    return facts;
}

}  // namespace vc::a32x
