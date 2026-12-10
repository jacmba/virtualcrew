#pragma once

#include <array>
#include <string>

#include "domain/Sop.h"

namespace vc::a32x {

inline const std::string FLIGHT_CONTROL_CHECK_ID = "flightControlCheck";

/**
 * Flight control check during the taxi, Airbus style: the pilot flying ("Flight control check") moves the sidestick and
 * the rudder pedals to their stops; the pilot monitoring calls "Full up", "Full down", "Neutral" for the pitch, "Full
 * left", "Full right", "Neutral" for the roll and again for the rudder. The secondary button ends the check.
 *
 * The axes are the control surface positions (A:ELEVATOR POSITION, AILERON, RUDDER), the signs are not verified in the
 * simulator (see A32xVariables.h).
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
    struct AxisState {
        bool negative = false;
        bool positive = false;
        bool neutral = false;
    };

    bool running_ = false;
    bool done_ = false;
    std::array<AxisState, 3> axes_{};
};

}  // namespace vc::a32x
