#pragma once

#include <vector>

#include "application/Settings.h"
#include "application/ports/SimulatorPort.h"

namespace vc::app {

/**
 * The buttons of the crew pressed on the keyboard (global shortcut) or on a game controller (driven port, next to the
 * simulator events). All calls are made from the thread of the session.
 */
class ButtonInputPort {
public:
    virtual ~ButtonInputPort() = default;

    /**
     * Listens to the buttons of kind Keyboard and Joystick; the other kinds are ignored. Replaces the previous binding.
     * A note says where a binding comes from, to be logged with it (e.g. "aircraft override a32x"); empty: the general one.
     */
    virtual void bind(const ButtonBinding& primary, const ButtonBinding& secondary, std::string_view primaryNote = {},
                      std::string_view secondaryNote = {}) = 0;

    /** Requests (PrimaryButton, SecondaryButton) received since the last call */
    [[nodiscard]] virtual std::vector<SimulatorRequest> takeRequests() = 0;
};

}  // namespace vc::app
