#pragma once

#include <functional>

#include "application/Settings.h"

namespace vc::app {

/**
 * Observes a key or a controller button while it is held, without taking it from the other applications (driven
 * port): the push-to-talk of an ATC network client, for the soft mute. The handler is called from the thread of the
 * session when the state changes.
 */
class HoldObserverPort {
public:
    virtual ~HoldObserverPort() = default;

    /** Observes a binding of kind Keyboard or Joystick; any other kind stops the observation */
    virtual void bind(const ButtonBinding& binding) = 0;
    [[nodiscard]] virtual bool held() const = 0;
    virtual void setHandler(std::function<void(bool held)> handler) = 0;
};

}  // namespace vc::app
