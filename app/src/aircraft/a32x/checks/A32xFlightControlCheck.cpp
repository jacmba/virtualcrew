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
    /** Phrases of the negative and positive full deflections */
    const char* negative;
    const char* positive;
};

// The rudder gets more tolerance than the sidestick: pedals with a sensitivity curve often never reach the stop, and the
// elevator surface does not travel as far as the stick on the ground.
// TODO(a32x): verify the signs in the Fenix (elevator: negative is up, aileron and rudder: negative is left, assumed)
constexpr Axis AXES[] = {
    {{Source{var::ElevatorPosition, 0.6, 0.12}, Source{var::SidestickPitch, 0.9, 0.12}}, "fullUp", "fullDown"},
    {{Source{var::AileronPosition, 0.9, 0.05}, Source{var::SidestickRoll, 0.9, 0.05}}, "fullLeft", "fullRight"},
    {{Source{var::RudderPosition, 0.7, 0.1}, Source{{}, 0.0, 0.0}}, "fullLeft", "fullRight"},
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
        auto& axis = axes_[i];
        bool negativeNow = false;
        bool positiveNow = false;
        bool neutralNow = true;
        bool anyReadable = false;
        for (std::size_t s = 0; s < AXES[i].sources.size(); ++s) {
            const auto& source = AXES[i].sources[s];
            if (source.variable.empty()) {
                continue;
            }
            const double value = context.aircraft.read(source.variable);
            if (std::isnan(value)) {
                continue;
            }
            anyReadable = true;
            if (value <= -source.full) {
                negativeNow = true;
                axis.used[s] = true;
            } else if (value >= source.full) {
                positiveNow = true;
                axis.used[s] = true;
            }
            // neutral: every source which has been at a stop is back near zero
            if (axis.used[s] && std::abs(value) > source.neutral) {
                neutralNow = false;
            }
        }
        if (!anyReadable) {
            continue;
        }
        if (negativeNow && !axis.negative) {
            axis.negative = true;
            output.say(Utterance::pm(AXES[i].negative));
        } else if (positiveNow && !axis.positive) {
            axis.positive = true;
            output.say(Utterance::pm(AXES[i].positive));
        } else if (neutralNow && !negativeNow && !positiveNow && axis.negative && axis.positive && !axis.neutral) {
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
