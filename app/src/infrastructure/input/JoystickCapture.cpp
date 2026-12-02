#include "infrastructure/input/JoystickCapture.h"

namespace vc::infra {

void JoystickCapture::start() {
    active_ = true;
    baseline_.clear();
    reader_.rescan();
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
        const auto [it, isNew] = baseline_.try_emplace(state.id, state.buttons);
        auto& baseline = it->second;
        if (isNew) {
            continue;  // connected while capturing: its held buttons do not count
        }
        const unsigned long pressed = state.buttons & ~baseline;
        baseline &= state.buttons;  // a button released and pressed again counts
        // Same source as the runtime (joyGetPosEx dwButtons): buttons 1..32 only
        for (unsigned bit = 0; bit < kJoystickMaxButton; ++bit) {
            if ((pressed >> bit) & 1ul) {
                const std::string device = !state.key.empty()    ? state.key
                                           : !state.name.empty() ? state.name
                                                                 : std::to_string(state.id);
                return joystickValue(device, bit + 1, state.label);
            }
        }
    }
    return std::nullopt;
}

}  // namespace vc::infra
