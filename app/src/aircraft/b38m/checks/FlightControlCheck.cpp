#include "FlightControlCheck.h"

#include <algorithm>
#include <cmath>

#include "aircraft/b38m/B38mVariables.h"

namespace vc::b38m {

using domain::CrewOutput;
using domain::Utterance;

namespace {

constexpr double FULL = 0.9;
constexpr double NEUTRAL = 0.05;

struct Axis {
    std::string_view variable;
    /** Phrases of the negative and positive full deflections */
    const char* negative;
    const char* positive;
};

// TODO(b38m): verify the signs of the yoke axes in the Asobo 737 (positive Y assumed aft)
constexpr Axis AXES[] = {
    {var::YokeY, "fullForward", "fullAft"},
    {var::YokeX, "fullLeft", "fullRight"},
    {var::RudderPedal, "fullLeft", "fullRight"},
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
        if (value <= -FULL && !axis.negative) {
            axis.negative = true;
            output.say(Utterance::pm(AXES[i].negative));
        } else if (value >= FULL && !axis.positive) {
            axis.positive = true;
            output.say(Utterance::pm(AXES[i].positive));
        } else if (std::abs(value) <= NEUTRAL && axis.negative && axis.positive && !axis.neutral) {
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
