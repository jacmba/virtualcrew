#pragma once

#include <array>
#include <string>

#include "domain/Sop.h"

namespace vc::a32x {

inline const std::string FLIGHT_CONTROL_CHECK_ID = "flightControlCheck";

/**
 * Flight control check during the taxi, Airbus style: the pilot flying ("Flight control check") moves the sidestick and
 * the rudder pedals to their stops; the pilot monitoring answers "Ready", observes the F/CTL page and calls "Full up",
 * "Full down", "Neutral" for the pitch, "Full left", "Full right", "Neutral" for the roll, then for the rudder "Full left",
 * "Full right", "Neutral". The inputs are expected in that order (elevator, ailerons, rudder): what is done out of order is
 * ignored until the expected input comes. The secondary button ends the check.
 *
 * The axes are the control surface positions (A:ELEVATOR POSITION, AILERON, RUDDER) and, for the pitch and the roll, the
 * sidestick input of the Fenix (L:N_FC_SIDESTICK_CAPT_PITCH / ROLL): the Fenix may not drive the stock elevator on the
 * ground (the elevator went unobserved in a real flight). Signs and scales are not verified in the simulator (see
 * A32xVariables.h).
 */
class A32xFlightControlCheck final : public domain::InteractiveCheck {
public:
    [[nodiscard]] std::string id() const override { return FLIGHT_CONTROL_CHECK_ID; }
    domain::CrewOutput start() override;
    domain::CrewOutput update(const domain::SopContext& context) override;
    void skip() override;
    void reset() override;
    [[nodiscard]] bool running() const override { return running_; }
    [[nodiscard]] bool done() const override { return done_; }

private:
    static constexpr std::size_t MAX_SOURCES = 2;

    bool running_ = false;
    bool done_ = false;
    /** The input expected: 3 per axis (first stop, second stop, neutral), elevator, ailerons, rudder */
    std::size_t step_ = 0;
    /** The sources of the current axis which have been at a stop: they must be back to neutral */
    std::array<bool, MAX_SOURCES> used_{};
};

}  // namespace vc::a32x
