#include "A32xMonitors.h"

#include <cmath>

#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xVariables.h"
#include "domain/Phrases.h"

namespace vc::a32x {

using domain::CrewOutput;
using domain::FlightPhase;
using domain::Utterance;

namespace {

constexpr double TEN_THOUSAND_FEET = 10000.0;
constexpr double TEN_THOUSAND_HYSTERESIS = 500.0;
/** Deviation calls: below this radio altitude, in feet */
constexpr double DEVIATION_CALL_HEIGHT = 100.0;
/** "Pitch, pitch" at this pitch (absolute value, the sign of the simvar is not relied on), in degrees */
constexpr double PITCH_CALL = 10.0;
/** "Bank, bank" at this bank, in degrees */
constexpr double BANK_CALL = 7.0;
/** "No spoilers" if they are not out this long after the touchdown, in milliseconds */
constexpr domain::TimeMs SPOILERS_LATEST_MS = 3000;
/** "No reverse" if the levers are in the reverse range this long without deployed reversers, in milliseconds */
constexpr domain::TimeMs REVERSE_LATEST_MS = 2500;
/** "Decel": deceleration from this rate (1.5 m/s2 is 2.9 kt/s); "No decel" if not reached this long after the touchdown */
constexpr double DECEL_RATE = 2.9;
constexpr domain::TimeMs DECEL_LATEST_MS = 5000;
/** Interval of the ground speed samples of the deceleration, in milliseconds */
constexpr domain::TimeMs DECEL_SAMPLE_MS = 1000;
constexpr double SEVENTY_KNOTS = 70.0;
/** The transition is called when the aircraft was this far below the altitude (or above the level) before, in feet */
constexpr double TRANSITION_MARGIN = 500.0;

bool phaseIn(const domain::SopContext& context, std::initializer_list<FlightPhase> phases) {
    const auto phase = context.crew.phase();
    for (const auto candidate : phases) {
        if (phase == candidate) {
            return true;
        }
    }
    return false;
}

/** The pilot monitoring says the phrases in a row; the gestures start with the first one */
void speak(CrewOutput& output, const std::vector<domain::PhraseId>& parts, domain::Gestures gestures) {
    auto utterances = domain::phrases::say(domain::CrewRole::PilotMonitoring, parts);
    if (!utterances.empty()) {
        utterances.front().actions = std::move(gestures);
    }
    for (auto& utterance : utterances) {
        output.say(std::move(utterance));
    }
}

}  // namespace

CrewOutput TenThousandMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    const auto& aircraft = context.aircraft;
    if (!state::airborne(aircraft)) {
        reset();
        return output;
    }
    const double altitude = state::value(aircraft, var::IndicatedAltitude);
    const double vs = state::value(aircraft, var::VerticalSpeed);
    if (altitude < TEN_THOUSAND_FEET - TEN_THOUSAND_HYSTERESIS) {
        belowSeen_ = true;
    }
    if (altitude > TEN_THOUSAND_FEET + TEN_THOUSAND_HYSTERESIS) {
        aboveSeen_ = true;
    }
    const bool climbPhase = phaseIn(context, {FlightPhase::Takeoff, FlightPhase::AfterTakeoff, FlightPhase::Climb,
                                              FlightPhase::GoAround, FlightPhase::Cruise});
    const bool descentPhase = phaseIn(context, {FlightPhase::Cruise, FlightPhase::DescentPreparation,
                                                FlightPhase::Descent, FlightPhase::Approach});
    if (belowSeen_ && climbPhase && altitude >= TEN_THOUSAND_FEET && vs > 0.0) {
        belowSeen_ = false;
        output.say(Utterance::pf("tenThousandChecks"));
        output.say(Utterance::pm("tenThousandFeet"));
    } else if (aboveSeen_ && descentPhase && altitude <= TEN_THOUSAND_FEET && vs < 0.0) {
        aboveSeen_ = false;
        output.say(Utterance::pf("tenThousandChecks"));
        output.say(Utterance::pm("tenThousandFeet"));
    }
    return output;
}

void TenThousandMonitor::reset() {
    belowSeen_ = false;
    aboveSeen_ = false;
}

CrewOutput TransitionMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    const auto& aircraft = context.aircraft;
    if (!state::airborne(aircraft)) {
        reset();
        return output;
    }
    const bool firstOfficer = context.virtualSeat == domain::Seat::FirstOfficer;
    const double indicated = state::value(aircraft, var::IndicatedAltitude);
    // the flight level is read from the pressure altitude (independent of the baro setting)
    const double pressure = aircraft.read(var::PressureAltitude);
    const double flightLevelAltitude = std::isnan(pressure) ? indicated : pressure;
    const double vs = state::value(aircraft, var::VerticalSpeed);
    const double transitionAltitude = state::transitionAltitude(aircraft);
    const double transitionLevel = state::transitionLevelFeet(aircraft);

    if (indicated < transitionAltitude - TRANSITION_MARGIN) {
        belowSeen_ = true;
    }
    if (flightLevelAltitude > transitionLevel + TRANSITION_MARGIN) {
        aboveSeen_ = true;
    }
    const bool climbPhase = phaseIn(context, {FlightPhase::Takeoff, FlightPhase::AfterTakeoff, FlightPhase::Climb,
                                              FlightPhase::GoAround, FlightPhase::Cruise});
    const bool descentPhase = phaseIn(context, {FlightPhase::Cruise, FlightPhase::DescentPreparation,
                                                FlightPhase::Descent, FlightPhase::Approach});
    if (belowSeen_ && climbPhase && indicated >= transitionAltitude && vs > 0.0) {
        belowSeen_ = false;
        domain::Gestures gestures;
        if (state::baroInQnh(aircraft, firstOfficer).value_or(false)) {
            gestures = controls::baroStandard(firstOfficer);
        }
        speak(output, {"transitionStandardSet"}, std::move(gestures));
    } else if (aboveSeen_ && descentPhase && flightLevelAltitude <= transitionLevel && vs < 0.0) {
        aboveSeen_ = false;
        domain::Gestures gestures;
        if (!state::baroInQnh(aircraft, firstOfficer).value_or(true)) {
            gestures = controls::baroQnh(firstOfficer);
        }
        std::vector<domain::PhraseId> parts;
        if (const auto readout = state::baroReadout(aircraft, firstOfficer)) {
            parts.emplace_back(readout->inches ? "transitionAltimeter" : "transitionQnh");
            const auto digits = domain::phrases::digits(readout->digits);
            parts.insert(parts.end(), digits.begin(), digits.end());
        } else {
            parts.emplace_back("transitionQnh");
        }
        parts.emplace_back("afSet");
        speak(output, parts, std::move(gestures));
    }
    return output;
}

void TransitionMonitor::reset() {
    belowSeen_ = false;
    aboveSeen_ = false;
}

CrewOutput LandingMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!phaseIn(context, {FlightPhase::Approach, FlightPhase::Landing})) {
        reset();
        return output;
    }
    if (state::onGround(context.aircraft)) {
        rollout(context, output);
    } else {
        // in the air again (go-around) or still on the approach: the rollout starts over
        touchdown_.reset();
        spoilers_ = reverse_ = decel_ = seventyKnots_ = false;
        reverseSelected_.reset();
        deviations(context, output);
    }
    return output;
}

void LandingMonitor::deviations(const domain::SopContext& context, CrewOutput& output) {
    const auto& aircraft = context.aircraft;
    if (state::value(aircraft, var::RadioAltitude) > DEVIATION_CALL_HEIGHT) {
        return;
    }
    if (!pitchCalled_ && std::abs(state::value(aircraft, var::Pitch)) >= PITCH_CALL) {
        pitchCalled_ = true;
        output.say(Utterance::pm("pitchPitch"));
    }
    if (!bankCalled_ && std::abs(state::value(aircraft, var::Bank)) >= BANK_CALL) {
        bankCalled_ = true;
        output.say(Utterance::pm("bankBank"));
    }
}

void LandingMonitor::rollout(const domain::SopContext& context, CrewOutput& output) {
    const auto& aircraft = context.aircraft;
    if (!touchdown_) {
        touchdown_ = context.now;
        sampleAt_ = context.now;
        sampleSpeed_ = state::groundSpeed(aircraft);
    }
    const auto elapsed = context.now - *touchdown_;

    if (!spoilers_) {
        if (state::spoilersDeployed(aircraft)) {
            spoilers_ = true;
            output.say(Utterance::pm("spoilers"));
        } else if (elapsed > SPOILERS_LATEST_MS) {
            spoilers_ = true;
            output.say(Utterance::pm("noSpoilers"));
        }
    }
    if (!reverse_) {
        if (state::reversersDeployed(aircraft)) {
            reverse_ = true;
            output.say(Utterance::pm("reverseGreen"));
        } else if (state::thrustLeversReverse(aircraft)) {
            if (!reverseSelected_) {
                reverseSelected_ = context.now;
            } else if (context.now - *reverseSelected_ > REVERSE_LATEST_MS) {
                reverse_ = true;
                output.say(Utterance::pm("noReverse"));
            }
        } else {
            reverseSelected_.reset();
        }
    }
    if (!decel_ && context.now - sampleAt_ >= DECEL_SAMPLE_MS) {
        const double speed = state::groundSpeed(aircraft);
        const double rate = (sampleSpeed_ - speed) / (static_cast<double>(context.now - sampleAt_) / 1000.0);
        sampleAt_ = context.now;
        sampleSpeed_ = speed;
        if (rate >= DECEL_RATE) {
            decel_ = true;
            output.say(Utterance::pm("decel"));
        } else if (elapsed > DECEL_LATEST_MS) {
            decel_ = true;
            output.say(Utterance::pm("noDecel"));
        }
    }
    if (!seventyKnots_ && state::ias(aircraft) <= SEVENTY_KNOTS) {
        seventyKnots_ = true;
        output.say(Utterance::pm("seventyKnots"));
    }
}

void LandingMonitor::reset() {
    pitchCalled_ = bankCalled_ = false;
    touchdown_.reset();
    spoilers_ = reverse_ = decel_ = seventyKnots_ = false;
    reverseSelected_.reset();
}

}  // namespace vc::a32x
