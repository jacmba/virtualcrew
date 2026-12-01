#pragma once

#include "domain/CrewTypes.h"

namespace vc::app {

/** Monotonic time in milliseconds (driven port) */
class Clock {
public:
    virtual ~Clock() = default;

    [[nodiscard]] virtual domain::TimeMs nowMs() const = 0;
};

}  // namespace vc::app
