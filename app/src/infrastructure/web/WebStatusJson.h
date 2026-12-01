#pragma once

#include <QJsonObject>

#include "application/CrewStatusView.h"

namespace vc::infra {

/** Maximum number of log entries sent to the panel */
inline constexpr int kWebStatusMaxLogEntries = 20;

/** Serialises the read model of the crew for the web panel (GET /api/status) */
QJsonObject statusToJson(const app::CrewStatusView& status);

}  // namespace vc::infra
