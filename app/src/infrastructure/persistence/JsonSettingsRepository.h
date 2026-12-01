#pragma once

#include <QString>

#include "application/ports/SettingsRepository.h"

namespace vc::infra {

/** Settings stored as a JSON file. Loading is tolerant: missing or invalid fields keep their defaults. */
class JsonSettingsRepository final : public app::SettingsRepository {
public:
    explicit JsonSettingsRepository(QString path);

    [[nodiscard]] app::Settings load() const override;
    void save(const app::Settings& settings) override;

    /** <AppConfigLocation>/settings.json */
    [[nodiscard]] static QString defaultPath();

private:
    QString path_;
};

}  // namespace vc::infra
