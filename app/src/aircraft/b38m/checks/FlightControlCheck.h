#pragma once

#include <array>
#include <string>

#include "domain/Sop.h"

namespace vc::b38m {

inline const std::string FLIGHT_CONTROL_CHECK_ID = "flightControlCheck";

/**
 * Flight control check before taxi: the pilot flying ("Flight control check") moves the control wheel, the control
 * column and the rudder pedals to their stops; the pilot monitoring calls each full deflection and the return to
 * neutral. The secondary button ends the check.
 */
class FlightControlCheck final : public domain::InteractiveCheck {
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

}  // namespace vc::b38m
