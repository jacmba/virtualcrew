#pragma once

#include <QJsonObject>
#include <QString>
#include <optional>
#include <vector>

#include "application/AircraftModule.h"
#include "application/CrewStatusView.h"

namespace vc::infra {

/** Maximum number of log entries sent to the panel */
inline constexpr int kWebStatusMaxLogEntries = 20;

/** Serialises the read model of the crew for the web panel (GET /api/status) */
QJsonObject statusToJson(const app::CrewStatusView& status);

/** "takeoff" / "approach" of the URLs of the briefing, nullopt for anything else */
std::optional<domain::BriefingKind> briefingKindFromName(const QString& name);

/** Form of a briefing (GET /api/briefing/<kind>): {"kind", "title", "fields": [{"key", "label", "value"}]} */
QJsonObject briefingToJson(domain::BriefingKind kind, const std::vector<app::BriefingField>& fields);

/** Values entered in the form, {"key": "value"}; values are trimmed, non-string values are ignored */
domain::BriefingValues briefingValuesFromJson(const QJsonObject& json);

}  // namespace vc::infra
