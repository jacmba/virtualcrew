#pragma once

#include <optional>
#include <string>

namespace vc::app {

/** Detects the game controller button the user presses, to bind it to a crew button (used by the settings UI) */
class ControllerCapture {
public:
    virtual ~ControllerCapture() = default;

    /** Starts listening: the buttons already held are ignored until released */
    virtual void start() = 0;
    virtual void stop() = 0;

    /** Binding value ("<device>/<button>") of the first button pressed since start(), if any */
    [[nodiscard]] virtual std::optional<std::string> takePressed() = 0;
};

}  // namespace vc::app
