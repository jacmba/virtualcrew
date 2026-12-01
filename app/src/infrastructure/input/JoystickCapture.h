#pragma once

#include <map>

#include "application/ports/ControllerCapture.h"
#include "infrastructure/input/JoystickReader.h"

namespace vc::infra {

/** Detects the game controller button pressed by the user (WinMM) */
class JoystickCapture final : public app::ControllerCapture {
public:
    void start() override;
    void stop() override;
    [[nodiscard]] std::optional<std::string> takePressed() override;

private:
    JoystickReader reader_;
    bool active_ = false;
    /** Buttons considered pressed already, by device id: they do not count until released */
    std::map<unsigned, unsigned long> baseline_;
};

}  // namespace vc::infra
