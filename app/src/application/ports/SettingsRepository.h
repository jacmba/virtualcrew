#pragma once

#include "application/Settings.h"

namespace vc::app {

/** Persistence of the settings (driven port) */
class SettingsRepository {
public:
    virtual ~SettingsRepository() = default;

    /** The saved settings, the defaults if none */
    [[nodiscard]] virtual Settings load() const = 0;
    virtual void save(const Settings& settings) = 0;
};

}  // namespace vc::app
