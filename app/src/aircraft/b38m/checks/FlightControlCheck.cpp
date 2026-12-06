#include "FlightControlCheck.h"

#include <algorithm>
#include <cmath>

#include "aircraft/b38m/B38mVariables.h"

namespace vc::b38m {

using domain::CrewOutput;
using domain::Utterance;

namespace {

// The rudder gets more tolerance than the yoke: with the pedal sensitivity curves users apply, the pedals often never
// reach 0.9 and the calls would never happen.
constexpr double YOKE_FULL = 0.9;
constexpr double YOKE_NEUTRAL = 0.05;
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

// TODO(b38m): verify the signs of the yoke axes in the Asobo 737 (positive Y assumed aft)
constexpr Axis AXES[] = {
    {var::YokeY, YOKE_FULL, YOKE_NEUTRAL, "fullForward", "fullAft"},
    {var::YokeX, YOKE_FULL, YOKE_NEUTRAL, "fullLeft", "fullRight"},
    {var::RudderPedal, RUDDER_FULL, RUDDER_NEUTRAL, "fullLeft", "fullRight"},
};

}  // namespace

CrewOutput FlightControlCheck::start() {
    running_ = true;
    done_ = false;
    axes_ = {};
    CrewOutput output;
    output.say(Utterance::pf("flightControlCheck"));
    return output;
}

CrewOutput FlightControlCheck::update(const domain::SopContext& context) {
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

void FlightControlCheck::skip() {
    running_ = false;
    done_ = true;
}

void FlightControlCheck::reset() {
    running_ = false;
    done_ = false;
    axes_ = {};
}

}  // namespace vc::b38m
