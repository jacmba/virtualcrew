#pragma once

#include <chrono>

#include "application/ports/Clock.h"

namespace vc::infra {

/** Clock based on std::chrono::steady_clock: milliseconds since construction */
class SteadyClock final : public app::Clock {
public:
    SteadyClock() : start_(std::chrono::steady_clock::now()) {}

    [[nodiscard]] domain::TimeMs nowMs() const override {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start_)
            .count();
    }

private:
    std::chrono::steady_clock::time_point start_;
};

}  // namespace vc::infra
