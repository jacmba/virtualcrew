#pragma once

#include <string>

#include "domain/Sop.h"

namespace vc::a32x {

inline const std::string BRAKE_CHECK_ID = "brakeCheck";

/** Pedal travel from which a brake pedal counts as pressed */
inline constexpr double BRAKE_CHECK_PRESSURE = 0.3;

/**
 * Brake check at the start of the taxi, Airbus style: the pilot flying announces "Brake check" and presses the brake
 * pedals; the pilot monitoring watches the brake pressure indicator and answers "Pressure zero" once both pedals have been
 * pressed at least 30 percent (the pressure on the triple indicator is zero when the pedals are released and the
 * alternate braking is not needed). The secondary button ends the check.
 *
 * The pedals are the stock brake position and the Fenix pedal input, both unverified in the simulator (A32xVariables.h).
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

private:
    bool running_ = false;
    bool done_ = false;
    bool leftPressed_ = false;
    bool rightPressed_ = false;
};

}  // namespace vc::a32x
