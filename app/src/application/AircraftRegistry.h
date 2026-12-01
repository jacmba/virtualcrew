#pragma once

#include <memory>
#include <vector>

#include "application/AircraftModule.h"

namespace vc::app {

/** The supported aircraft */
class AircraftRegistry {
public:
    void add(std::unique_ptr<AircraftModule> module) { modules_.push_back(std::move(module)); }

    /** The module of the aircraft, nullptr if not supported */
    [[nodiscard]] const AircraftModule* find(const AircraftIdentity& aircraft) const {
        for (const auto& module : modules_) {
            if (module->matches(aircraft)) {
                return module.get();
            }
        }
        return nullptr;
    }

    [[nodiscard]] const std::vector<std::unique_ptr<AircraftModule>>& modules() const { return modules_; }

private:
    std::vector<std::unique_ptr<AircraftModule>> modules_;
};

}  // namespace vc::app
