#include "CabinMonitor.h"

#include <cmath>

#include "application/crew/CabinControls.h"
#include "domain/SessionVariables.h"

namespace vc::app::crew {

using domain::CrewOutput;
using domain::FlightPhase;
using domain::SopContext;
using domain::Utterance;

namespace {

constexpr double TEN_THOUSAND_FEET = 10000.0;
constexpr double TWENTY_THOUSAND_FEET = 20000.0;
constexpr double SERVICE_ALTITUDE = 25000.0;
/** Ground speed above which the aircraft taxies, in knots */
constexpr double TAXI_SPEED = 3.0;
/** Ground speed below which the aircraft has left the runway, in knots */
constexpr double RUNWAY_EXIT_SPEED = 30.0;
/** Pause after a door knock or a chime before the voice, in milliseconds */
constexpr int KNOCK_PAUSE_MS = 900;
constexpr int CHIME_PAUSE_MS = 500;

bool phaseIn(FlightPhase phase, std::initializer_list<FlightPhase> phases) {
    for (const auto candidate : phases) {
        if (phase == candidate) {
            return true;
        }
    }
    return false;
}

/** The announcement to the cabin: the PA chime, then the text */
void announce(CrewOutput& output, const char* phrase) {
    output.say(Utterance::cabinEffect("paChime").withPause(CHIME_PAUSE_MS));
    output.say(Utterance::pa(phrase));
}

/** The flight attendant calls the cockpit: the chime, then the text */
void call(CrewOutput& output, const char* phrase) {
    output.say(Utterance::effect("interphoneChime").withPause(CHIME_PAUSE_MS));
    output.say(Utterance::interphone(phrase));
}

}  // namespace

CabinMonitor::CabinMonitor(std::shared_ptr<const CabinFacts> facts) : facts_(std::move(facts)) {}

void CabinMonitor::reset() {
    *this = CabinMonitor(facts_);
}

CrewOutput CabinMonitor::update(const SopContext& context) {
    CrewOutput output;
    const auto phase = context.crew.phase();
    const auto& aircraft = context.aircraft;
    if (phase == FlightPhase::Idle) {
        return output;
    }
    // an aircraft reader that does not know the setting (NaN): the cabin crew is there
    const double setting = aircraft.read(domain::session::CabinCrewEnabled);
    if (!std::isnan(setting) && setting == 0.0) {
        doorsArmedAt_.reset();
        jetwayAwayAt_.reset();
        return output;
    }
    const auto& crew = context.crew;
    const auto facts = facts_->read(context);
    const double altitude = facts.altitude;
    const double verticalSpeed = facts.verticalSpeed;
    const bool knownAltitude = !std::isnan(altitude);
    const bool cabinBusy = aircraft.read(domain::session::CabinBusy) == 1.0;

    // the preflight events scale with the preflight of the aircraft (the constants are for 30 minutes)
    const auto preflightElapsed = crew.preflightElapsedMs();
    const auto preflightDuration = crew.preflightDurationMs();

    // 1. the cabin is ready, boarding
    if (!cabinReady_ && phase == FlightPhase::Preflight &&
        preflightElapsed >= scaledPreflightTime(CABIN_READY_AT_MS, preflightDuration)) {
        cabinReady_ = true;
        output.say(Utterance::effect("doorKnock").withPause(KNOCK_PAUSE_MS));
        output.say(Utterance::interphone("attendantCabinReady"));
        output.say(Utterance::pf("boardingApproved"));
    }

    // 2. boarding announcement
    if (!boardingWelcome_ && phase == FlightPhase::Preflight &&
        preflightElapsed >= scaledPreflightTime(BOARDING_WELCOME_AT_MS, preflightDuration)) {
        boardingWelcome_ = true;
        announce(output, "attendantBoardingWelcome");
    }

    // 3. end of the preflight: doors armed
    if (!doorsArm_ && phaseIn(phase, {FlightPhase::Preflight, FlightPhase::BeforeStart}) &&
        facts.cockpitPreparationDone) {
        doorsArm_ = true;
        // the cabin crew closes the doors first (never opens one); the jetway goes away a little later. The simulator
        // has no state for the jetway and the boarding stairs and the events are toggles, so they are only sent when a
        // door was open, i.e. when something was probably attached. The stairs (TOGGLE_RAMPTRUCK) are not sent: with a
        // jetway at the gate the toggle would call stairs instead of sending them away, and nothing tells them apart.
        if (facts.anyDoorOpen) {
            output.act(closeDoors());
            jetwayAwayAt_ = context.now + JETWAY_REMOVAL_DELAY_MS;
        }
        announce(output, "attendantDoorsArm");
        doorsArmedAt_ = context.now + DOORS_ARMED_DELAY_MS;
    }
    if (jetwayAwayAt_ && context.now >= *jetwayAwayAt_) {
        jetwayAwayAt_.reset();
        output.act(removeJetway());
    }
    if (doorsArmedAt_ && context.now >= *doorsArmedAt_) {
        doorsArmedAt_.reset();
        call(output, "attendantDoorsArmed");
        output.say(Utterance::pf("thankYou"));
    }

    // 4. first engine start: safety demonstration, then the dimmed lights at night (same channel, in order)
    if (!safetyDemo_ && phase == FlightPhase::EngineStart) {
        safetyDemo_ = true;
        announce(output, "attendantSafetyDemo");
        if (facts.night) {
            output.say(Utterance::pa("attendantDimLights"));
        }
    }

    // 5. taxiing and the demonstration is over: cabin secure
    if (!cabinSecure_ && !cabinBusy && !doorsArmedAt_ &&
        ((phase == FlightPhase::Taxi && facts.groundSpeed > TAXI_SPEED) ||
         phase == FlightPhase::BeforeTakeoff)) {
        cabinSecure_ = true;
        facts_->onCabinEvent(CabinEvent::SecureForTakeoff);
        call(output, "attendantCabinSecure");
        output.say(Utterance::pm("foThanks"));
        output.say(Utterance::pm("cabinSecure"));
    }

    // 6. climb through ten thousand feet
    if (!seatbeltAdvice_ && phaseIn(phase, {FlightPhase::AfterTakeoff, FlightPhase::Climb}) && knownAltitude &&
        altitude >= TEN_THOUSAND_FEET && verticalSpeed > 0.0) {
        seatbeltAdvice_ = true;
        announce(output, "attendantSeatbeltAdvice");
    }

    // 7. cruise, or above 25000 ft in the climb, whichever first
    if (!serviceStart_ &&
        (phase == FlightPhase::Cruise ||
         (phase == FlightPhase::Climb && knownAltitude && altitude >= SERVICE_ALTITUDE))) {
        serviceStart_ = true;
        announce(output, "attendantServiceStart");
    }

    // 8. descending below 20000 ft
    if (!descent_ && phaseIn(phase, {FlightPhase::Descent, FlightPhase::Approach}) && knownAltitude &&
        altitude < TWENTY_THOUSAND_FEET && verticalSpeed < 0.0) {
        descent_ = true;
        announce(output, "attendantDescent");
    }

    // 9. gear down on the approach: the first officer tells the cabin crew (every approach)
    if (!phaseIn(phase, {FlightPhase::Approach, FlightPhase::Landing})) {
        landingTwoMinutes_ = false;
    } else if (!landingTwoMinutes_ && phase == FlightPhase::Approach && facts.gearDown) {
        landingTwoMinutes_ = true;
        facts_->onCabinEvent(CabinEvent::SecureForLanding);
        output.say(Utterance::pm("foLandingTwoMinutes"));
    }

    // the takeoff and the landing are over: the aircraft may reset the report of the cabin crew
    if (cabinSecure_ && !takeoffDone_ && phaseIn(phase, {FlightPhase::AfterTakeoff, FlightPhase::Climb})) {
        takeoffDone_ = true;
        facts_->onCabinEvent(CabinEvent::TakeoffDone);
    }
    if (!landed_ && phase == FlightPhase::AfterLanding) {
        landed_ = true;
        facts_->onCabinEvent(CabinEvent::Landed);
    }

    // 10. after landing, flaps up, off the runway
    if (!arrival_ && phase == FlightPhase::AfterLanding && facts.flapsUp &&
        facts.groundSpeed < RUNWAY_EXIT_SPEED) {
        arrival_ = true;
        announce(output, "attendantArrivalWelcome");
    }
    return output;
}

}  // namespace vc::app::crew
