#include "A32xFlightControlCheck.h"

#include <algorithm>
#include <cmath>

#include "aircraft/a32x/A32xVariables.h"

namespace vc::a32x {

using domain::CrewOutput;
using domain::Utterance;

namespace {

// The rudder gets more tolerance than the sidestick: pedals with a sensitivity curve often never reach the stop.
constexpr double STICK_FULL = 0.9;
constexpr double STICK_NEUTRAL = 0.05;
constexpr double RUDDER_FULL = 0.7;
constexpr double RUDDER_NEUTRAL = 0.1;

struct Axis {
    std::string_view variable;
    /** Deflection (absolute value) from which the axis counts as full, and below which as neutral */
    double full;
    double neutral;
    /** Phrases of the negative and positive full deflections */
    const char* negative;
    const char* positive;
};

// TODO(a32x): verify the signs in the Fenix (elevator: negative is up, aileron and rudder: negative is left, assumed)
constexpr Axis AXES[] = {
    {var::ElevatorPosition, STICK_FULL, STICK_NEUTRAL, "fullUp", "fullDown"},
    {var::AileronPosition, STICK_FULL, STICK_NEUTRAL, "fullLeft", "fullRight"},
    {var::RudderPosition, RUDDER_FULL, RUDDER_NEUTRAL, "fullLeft", "fullRight"},
};

}  // namespace

CrewOutput A32xFlightControlCheck::start() {
    running_ = true;
    done_ = false;
    axes_ = {};
    CrewOutput output;
    output.say(Utterance::pf("flightControlCheck"));
    return output;
}

CrewOutput A32xFlightControlCheck::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!running_) {
        return output;
    }
    for (std::size_t i = 0; i < std::size(AXES); ++i) {
        const double value = context.aircraft.read(AXES[i].variable);
        if (std::isnan(value)) {
            continue;
        }
        auto& axis = axes_[i];
        if (value <= -AXES[i].full && !axis.negative) {
            axis.negative = true;
            output.say(Utterance::pm(AXES[i].negative));
        } else if (value >= AXES[i].full && !axis.positive) {
            axis.positive = true;
            output.say(Utterance::pm(AXES[i].positive));
        } else if (std::abs(value) <= AXES[i].neutral && axis.negative && axis.positive && !axis.neutral) {
            axis.neutral = true;
            output.say(Utterance::pm("neutral"));
        }
    }
    if (std::all_of(axes_.begin(), axes_.end(), [](const AxisState& axis) { return axis.neutral; })) {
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
    axes_ = {};
}

}  // namespace vc::a32x
