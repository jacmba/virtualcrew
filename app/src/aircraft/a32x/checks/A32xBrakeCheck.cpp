#include "A32xBrakeCheck.h"

#include "aircraft/a32x/A32xControls.h"

namespace vc::a32x {

using domain::CrewOutput;
using domain::Utterance;

CrewOutput A32xBrakeCheck::start() {
    running_ = true;
    done_ = false;
    leftPressed_ = false;
    rightPressed_ = false;
    CrewOutput output;
    output.say(Utterance::pf("brakeCheck"));
    return output;
}

CrewOutput A32xBrakeCheck::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!running_) {
        return output;
    }
    const auto left = state::brakeLeft(context.aircraft);
    const auto right = state::brakeRight(context.aircraft);
    leftPressed_ = leftPressed_ || (left && *left >= BRAKE_CHECK_PRESSURE);
    rightPressed_ = rightPressed_ || (right && *right >= BRAKE_CHECK_PRESSURE);
    if (leftPressed_ && rightPressed_) {
        running_ = false;
        done_ = true;
        output.say(Utterance::pm("pressureZero"));
    }
    return output;
}

void A32xBrakeCheck::skip() {
    running_ = false;
    done_ = true;
}

void A32xBrakeCheck::reset() {
    running_ = false;
    done_ = false;
    leftPressed_ = false;
    rightPressed_ = false;
}

}  // namespace vc::a32x
