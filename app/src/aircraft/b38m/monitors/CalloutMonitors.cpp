#include "CalloutMonitors.h"

#include <cmath>

#include "aircraft/b38m/B38mControls.h"
#include "aircraft/b38m/B38mVariables.h"

namespace vc::b38m {

using domain::CrewOutput;
using domain::FlightPhase;
using domain::Utterance;

namespace {

/** N2 above which the starter cutout is normal, in percent */
constexpr double STARTER_CUTOUT_N2 = 50.0;
/** "One thousand to go": armed beyond this distance to the selected altitude, called within ONE_THOUSAND */
constexpr double ALTITUDE_ARM_DISTANCE = 1200.0;
constexpr double ONE_THOUSAND = 1000.0;
/** Vertical speed of a climb or descent towards the selected altitude, in ft/min */
constexpr double ALTITUDE_CHANGE_VS = 500.0;
/** Localizer and glideslope alive: deviation within the scale (NAV CDI / GSI, full scale 127) */
constexpr double ALIVE_DEVIATION = 120.0;
/** Speedbrakes extended, percent of the handle */
constexpr double SPEEDBRAKES_UP = 80.0;
/** Time after touchdown to call "Speedbrakes not up", in milliseconds */
constexpr domain::TimeMs SPEEDBRAKES_LATEST_MS = 3000;
constexpr double REVERSERS_DEPLOYED = 50.0;
constexpr double SIXTY_KNOTS = 60.0;

bool phaseIn(const domain::SopContext& context, std::initializer_list<FlightPhase> phases) {
    const auto phase = context.crew.phase();
    for (const auto candidate : phases) {
        if (phase == candidate) {
            return true;
        }
    }
    return false;
}

}  // namespace

CrewOutput EngineStartMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!phaseIn(context, {FlightPhase::Preflight, FlightPhase::BeforeStart, FlightPhase::EngineStart,
                           FlightPhase::AfterStart})) {
        starterWasOn_ = {};
        return output;
    }
    const std::string_view starters[] = {var::Engine1Starter, var::Engine2Starter};
    const std::string_view n2[] = {var::Engine1N2, var::Engine2N2};
    for (std::size_t i = 0; i < 2; ++i) {
        const bool on = context.aircraft.isOn(starters[i]);
        const double engineN2 = context.aircraft.read(n2[i]);
        if (starterWasOn_[i] && !on && (std::isnan(engineN2) || engineN2 >= STARTER_CUTOUT_N2)) {
            output.say(Utterance::pm("starterCutout"));
        }
        starterWasOn_[i] = on;
    }
    return output;
}

CrewOutput AltitudeMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!phaseIn(context, {FlightPhase::Climb, FlightPhase::Cruise, FlightPhase::DescentPreparation,
                           FlightPhase::Descent, FlightPhase::Approach, FlightPhase::GoAround})) {
        armed_ = false;
        return output;
    }
    const double altitude = context.aircraft.read(var::IndicatedAltitude);
    const double selected = context.aircraft.read(var::SelectedAltitude);
    const double vs = context.aircraft.read(var::VerticalSpeed);
    if (std::isnan(altitude) || std::isnan(selected) || std::isnan(vs)) {
        return output;
    }
    const double distance = selected - altitude;
    if (std::abs(distance) > ALTITUDE_ARM_DISTANCE) {
        armed_ = true;
        return output;
    }
    const bool towards = (distance > 0 && vs > ALTITUDE_CHANGE_VS) || (distance < 0 && vs < -ALTITUDE_CHANGE_VS);
    if (armed_ && towards && std::abs(distance) <= ONE_THOUSAND) {
        armed_ = false;
        output.say(Utterance::pm("oneThousandToGo"));
        output.say(Utterance::pf("check"));
    }
    return output;
}

CrewOutput ApproachMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!phaseIn(context, {FlightPhase::Descent, FlightPhase::Approach})) {
        reset();
        return output;
    }
    const auto& aircraft = context.aircraft;
    if (!localizer_ && aircraft.isOn(var::LocalizerReceived) &&
        std::abs(aircraft.read(var::LocalizerDeviation)) < ALIVE_DEVIATION) {
        localizer_ = true;
        output.say(Utterance::pm("localizerAlive"));
    }
    if (!glideslope_ && aircraft.isOn(var::GlideslopeReceived) &&
        std::abs(aircraft.read(var::GlideslopeDeviation)) < ALIVE_DEVIATION) {
        glideslope_ = true;
        output.say(Utterance::pm("glideslopeAlive"));
    }
    if (!oneThousand_ && state::airborne(aircraft) && aircraft.read(var::RadioAltitude) <= ONE_THOUSAND &&
        aircraft.read(var::VerticalSpeed) < 0.0) {
        oneThousand_ = true;
        output.say(Utterance::pm("oneThousand"));
    }
    return output;
}

void ApproachMonitor::reset() {
    localizer_ = false;
    glideslope_ = false;
    oneThousand_ = false;
}

CrewOutput RolloutMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    const auto& aircraft = context.aircraft;
    if (!phaseIn(context, {FlightPhase::Landing}) || !state::onGround(aircraft)) {
        reset();
        return output;
    }
    if (!touchdown_) {
        touchdown_ = context.now;
    }
    if (!speedbrakes_) {
        if (aircraft.read(var::SpeedbrakeHandle) >= SPEEDBRAKES_UP) {
            speedbrakes_ = true;
            output.say(Utterance::pm("speedbrakesUp"));
        } else if (context.now - *touchdown_ > SPEEDBRAKES_LATEST_MS) {
            speedbrakes_ = true;
            output.say(Utterance::pm("speedbrakesNotUp"));
        }
    }
    if (!reversers_ && aircraft.read(var::Engine1Reverser) >= REVERSERS_DEPLOYED &&
        aircraft.read(var::Engine2Reverser) >= REVERSERS_DEPLOYED) {
        reversers_ = true;
        output.say(Utterance::pm("reversersNormal"));
    }
    if (!sixtyKnots_ && state::ias(aircraft) <= SIXTY_KNOTS) {
        sixtyKnots_ = true;
        output.say(Utterance::pm("sixtyKnots"));
    }
    return output;
}

void RolloutMonitor::reset() {
    touchdown_.reset();
    speedbrakes_ = false;
    reversers_ = false;
    sixtyKnots_ = false;
}

}  // namespace vc::b38m
