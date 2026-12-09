#pragma once

#include <QJsonObject>
#include <QString>
#include <optional>
#include <vector>

#include "application/AircraftModule.h"
#include "application/CrewStatusView.h"
#include "application/LoadSheetRecord.h"

namespace vc::infra {

/** Maximum number of log entries sent to the panel */
inline constexpr int kWebStatusMaxLogEntries = 20;

/** Serialises the read model of the crew for the web panel (GET /api/status) */
QJsonObject statusToJson(const app::CrewStatusView& status);

/**
 * The load sheet and its signature (GET /api/loadsheet): {"available", "signed", "captain", "signedAtMs", "sheet": {...}}.
 * Weights are numbers in kilograms, a value the simulator did not give is null, never a guess. Without a sheet only
 * {"available": false}.
 */
QJsonObject loadSheetToJson(const std::optional<app::LoadSheetRecord>& record);

/** "takeoff" / "approach" of the URLs of the briefing, nullopt for anything else */
std::optional<domain::BriefingKind> briefingKindFromName(const QString& name);

/** Form of a briefing (GET /api/briefing/<kind>): {"kind", "title", "fields": [{"key", "label", "value"}]} */
QJsonObject briefingToJson(domain::BriefingKind kind, const std::vector<app::BriefingField>& fields);

/** Values entered in the form, {"key": "value"}; values are trimmed, non-string values are ignored */
domain::BriefingValues briefingValuesFromJson(const QJsonObject& json);

}  // namespace vc::infra
