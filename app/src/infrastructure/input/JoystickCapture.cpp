#include "infrastructure/input/JoystickCapture.h"

namespace vc::infra {

void JoystickCapture::start() {
    active_ = true;
    baseline_.clear();
    for (const auto& state : reader_.read()) {
        baseline_[state.id] = state.buttons;
    }
}

void JoystickCapture::stop() {
    active_ = false;
    baseline_.clear();
}

std::optional<std::string> JoystickCapture::takePressed() {
    if (!active_) {
        return std::nullopt;
    }
    for (const auto& state : reader_.read()) {
        auto& baseline = baseline_[state.id];
        const unsigned long pressed = state.buttons & ~baseline;
        baseline &= state.buttons;  // a button released and pressed again counts
        for (unsigned bit = 0; bit < 32; ++bit) {
            if ((pressed >> bit) & 1ul) {
                return joystickValue(state.name.empty() ? std::to_string(state.id) : state.name, bit + 1);
            }
        }
    }
    return std::nullopt;
}

}  // namespace vc::infra
