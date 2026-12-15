#pragma once

#include <deque>
#include <map>
#include <string>
#include <utility>

#include "domain/Sop.h"

namespace vc::a32x {

inline const std::string BRAKE_CHECK_ID = "brakeCheck";

/**
 * Reading (fraction) from which a brake pedal counts as pressed: a touch is enough. The stock brake position of the Fenix
 * does not follow the pedal linearly: the logs of 2026-12-14 show the check completing with the readings just over 0.15
 * (0.154, 0.162, 0.180) after a long press, and a 30 percent press did not reach 0.15 on 2026-12-13, so the readings of a
 * light press (10 to 30 percent of the pedal) are far below that. The Fenix variable stayed at 0.000 in both flights: only
 * the stock position moves. The pedals idle at zero (the check starts with the parking brake released).
 */
inline constexpr double BRAKE_CHECK_PRESSURE = 0.03;
/** Fallback when the pedals show nothing: the ground speed drops by this much (knots) ... */
inline constexpr double BRAKE_CHECK_DECELERATION = 3.0;
/** ... within this time (milliseconds) */
inline constexpr domain::TimeMs BRAKE_CHECK_DECELERATION_WINDOW_MS = 2000;

/**
 * Brake check at the start of the taxi, Airbus style: the pilot flying announces "Brake check" and presses the brake
 * pedals; the pilot monitoring watches the brake pressure indicator and answers "Pressure zero" once both pedals have been
 * pressed (BRAKE_CHECK_PRESSURE, a short press; each pedal at some moment of the check, not necessarily together). The
 * secondary button ends the check.
 *
 * The pedals are the stock brake position (also the per-wheel EX1 one) and the Fenix pedal input, all UNVERIFIED in the
 * simulator (A32xVariables.h): the peak values read are written once to the log (takeNote) so that the next flight tells
 * the real scale. If the variables show nothing, a clear deceleration of the aircraft (BRAKE_CHECK_DECELERATION in
 * BRAKE_CHECK_DECELERATION_WINDOW_MS) counts as the brake check done: the aircraft has been braked, on both sides as far as
 * can be told.
 */
class A32xBrakeCheck final : public domain::InteractiveCheck {
public:
    [[nodiscard]] std::string id() const override { return BRAKE_CHECK_ID; }
    domain::CrewOutput start() override;
    domain::CrewOutput update(const domain::SopContext& context) override;
    void skip() override;
    void reset() override;
    [[nodiscard]] bool running() const override { return running_; }
    [[nodiscard]] bool done() const override { return done_; }
    std::string takeNote() override;

private:
    /** The note of the log: how the check ended and what the pedals read */
    void note(const std::string& how);

    bool running_ = false;
    bool done_ = false;
    bool leftPressed_ = false;
    bool rightPressed_ = false;
    double leftPeak_ = 0.0;
    double rightPeak_ = 0.0;
    bool leftSeen_ = false;
    bool rightSeen_ = false;
    std::deque<std::pair<domain::TimeMs, double>> speeds_;
    std::map<std::string, double> rawPeaks_;
    std::string note_;
};

}  // namespace vc::a32x
