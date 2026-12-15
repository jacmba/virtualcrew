#include "A32xFlightControlCheck.h"

#include <algorithm>
#include <cmath>

#include "aircraft/a32x/A32xVariables.h"

namespace vc::a32x {

using domain::CrewOutput;
using domain::Utterance;

namespace {

/** A variable which shows the deflection of an axis, -1..+1 */
struct Source {
    std::string_view variable;
    /** Deflection (absolute value) from which the axis counts as full, and below which as neutral */
    double full;
    double neutral;
};

struct Axis {
    std::array<Source, 2> sources;
    /** The axis is asked first towards the positive stop (the elevator: up), then towards the negative one */
    bool positiveFirst;
    /** Phrases of the first and of the second full deflection */
    const char* first;
    const char* second;
};

// The rudder gets more tolerance than the sidestick: pedals with a sensitivity curve often never reach the stop, and the
// elevator surface does not travel as far as the stick on the ground.
// Signs (as the 737 module assumes for its yoke): the pitch is positive with the stick aft (elevator up, "full up"), the
// roll and the rudder are negative to the left. The flight of 2026-12-14 showed the pitch inverted with the first assumption
// (negative up). TODO(a32x): verify the roll and rudder signs in the Fenix.
constexpr Axis AXES[] = {
    {{Source{var::ElevatorPosition, 0.6, 0.12}, Source{var::SidestickPitch, 0.9, 0.12}}, true, "fullUp", "fullDown"},
    {{Source{var::AileronPosition, 0.9, 0.05}, Source{var::SidestickRoll, 0.9, 0.05}}, false, "fullLeft", "fullRight"},
    {{Source{var::RudderPosition, 0.7, 0.1}, Source{{}, 0.0, 0.0}}, false, "fullLeft", "fullRight"},
};

/** The steps of one axis: first stop, second stop, back to neutral */
constexpr std::size_t STEPS_PER_AXIS = 3;

}  // namespace

CrewOutput A32xFlightControlCheck::start() {
    running_ = true;
    done_ = false;
    step_ = 0;
    used_ = {};
    CrewOutput output;
    output.say(Utterance::pf("flightControlCheck"));
    // the first officer is ready: the captain can start moving the controls
    output.say(Utterance::pm("ready"));
    return output;
}

CrewOutput A32xFlightControlCheck::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!running_) {
        return output;
    }
    // the inputs are expected in order: elevator (up, down, neutral), ailerons (left, right, neutral), rudder (left, right,
    // neutral). What the pilot does out of that order is ignored until the expected input comes
    const std::size_t axisIndex = step_ / STEPS_PER_AXIS;
    const std::size_t stage = step_ % STEPS_PER_AXIS;
    const auto& axis = AXES[axisIndex];
    bool negativeNow = false;
    bool positiveNow = false;
    bool neutralNow = true;
    bool anyReadable = false;
    for (std::size_t s = 0; s < axis.sources.size(); ++s) {
        const auto& source = axis.sources[s];
        if (source.variable.empty()) {
            continue;
        }
        const double value = context.aircraft.read(source.variable);
        if (std::isnan(value)) {
            continue;
        }
        anyReadable = true;
        const bool negative = value <= -source.full;
        const bool positive = value >= source.full;
        negativeNow = negativeNow || negative;
        positiveNow = positiveNow || positive;
        // neutral: every source which has been at the expected stops is back near zero
        if (stage < 2 && (axis.positiveFirst == (stage == 0) ? positive : negative)) {
            used_[s] = true;
        }
        if (used_[s] && std::abs(value) > source.neutral) {
            neutralNow = false;
        }
    }
    if (!anyReadable) {
        return output;
    }
    if (stage == 0 || stage == 1) {
        const bool towardsPositive = axis.positiveFirst == (stage == 0);
        if (towardsPositive ? positiveNow : negativeNow) {
            output.say(Utterance::pm(stage == 0 ? axis.first : axis.second));
            ++step_;
        }
    } else if (neutralNow && !negativeNow && !positiveNow) {
        output.say(Utterance::pm("neutral"));
        ++step_;
        used_ = {};
    }
    if (step_ >= std::size(AXES) * STEPS_PER_AXIS) {
        running_ = false;
        done_ = true;
    }
    return output;
}

void A32xFlightControlCheck::skip() {
    running_ = false;
    done_ = true;
}

void A32xFlightControlCheck::reset() {
    running_ = false;
    done_ = false;
    step_ = 0;
    used_ = {};
}

}  // namespace vc::a32x
