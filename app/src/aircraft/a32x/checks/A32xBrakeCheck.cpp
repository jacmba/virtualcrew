#include "A32xBrakeCheck.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xVariables.h"

namespace vc::a32x {

using domain::CrewOutput;
using domain::Utterance;

namespace {

/** The readings of the pedals as the simulator gives them (UNVERIFIED), logged with their peaks */
constexpr std::string_view PEDAL_VARIABLES[] = {var::BrakeLeft,  var::BrakeLeftEx1,  var::FenixBrakeLeft,
                                                var::BrakeRight, var::BrakeRightEx1, var::FenixBrakeRight};

std::string number(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3f", value);
    return text;
}

}  // namespace

CrewOutput A32xBrakeCheck::start() {
    reset();
    running_ = true;
    CrewOutput output;
    output.say(Utterance::pf("brakeCheck"));
    return output;
}

CrewOutput A32xBrakeCheck::update(const domain::SopContext& context) {
    CrewOutput output;
    if (!running_) {
        return output;
    }
    // every tick: a short press is enough, each pedal at some moment of the check (the reading is the larger of the stock
    // position, its EX1 form and the Fenix input, as a fraction)
    const auto left = state::brakeLeft(context.aircraft);
    const auto right = state::brakeRight(context.aircraft);
    leftSeen_ = leftSeen_ || left.has_value();
    rightSeen_ = rightSeen_ || right.has_value();
    leftPeak_ = std::max(leftPeak_, left.value_or(0.0));
    rightPeak_ = std::max(rightPeak_, right.value_or(0.0));
    for (const auto name : PEDAL_VARIABLES) {
        const double read = context.aircraft.read(name);
        if (!std::isnan(read)) {
            auto [it, inserted] = rawPeaks_.try_emplace(std::string(name), read);
            it->second = std::max(it->second, read);
        }
    }
    leftPressed_ = leftPressed_ || (left && *left >= BRAKE_CHECK_PRESSURE);
    rightPressed_ = rightPressed_ || (right && *right >= BRAKE_CHECK_PRESSURE);
    // a pedal that cannot be read at all does not hold the check back once the other one has been pressed
    const bool pedals = (leftPressed_ || !leftSeen_) && (rightPressed_ || !rightSeen_) && (leftPressed_ || rightPressed_);

    // fallback: the pedals show nothing but the aircraft slows down clearly (it has been braked)
    const double speed = state::groundSpeed(context.aircraft);
    speeds_.emplace_back(context.now, speed);
    while (!speeds_.empty() && context.now - speeds_.front().first > BRAKE_CHECK_DECELERATION_WINDOW_MS) {
        speeds_.pop_front();
    }
    double fastest = speed;
    for (const auto& sample : speeds_) {
        fastest = std::max(fastest, sample.second);
    }
    const bool braked = !std::isnan(speed) && fastest - speed >= BRAKE_CHECK_DECELERATION;

    if (pedals || braked) {
        running_ = false;
        done_ = true;
        note(pedals ? "pedals" : "deceleration, pedals not seen");
        output.say(Utterance::pm("pressureZero"));
    }
    return output;
}

void A32xBrakeCheck::note(const std::string& how) {
    std::string text = "Brake check done by the " + how + ". Pedal peaks (fraction): left " + number(leftPeak_) + ", right " +
                       number(rightPeak_) + "; raw peaks (UNVERIFIED variables):";
    for (const auto name : PEDAL_VARIABLES) {
        const auto found = rawPeaks_.find(std::string(name));
        text += " " + std::string(name) + "=" + (found == rawPeaks_.end() ? "unread" : number(found->second));
    }
    note_ = std::move(text);
}

std::string A32xBrakeCheck::takeNote() {
    return std::exchange(note_, {});
}

void A32xBrakeCheck::skip() {
    if (running_) {
        note("secondary button (check ended by the pilot)");
    }
    running_ = false;
    done_ = true;
}

void A32xBrakeCheck::reset() {
    running_ = false;
    done_ = false;
    leftPressed_ = false;
    rightPressed_ = false;
    leftPeak_ = 0.0;
    rightPeak_ = 0.0;
    leftSeen_ = false;
    rightSeen_ = false;
    speeds_.clear();
    rawPeaks_.clear();
    note_.clear();
}

}  // namespace vc::a32x
