#include "WebStatusJson.h"

#include <QJsonArray>
#include <QString>

#include "domain/FlightPhase.h"

namespace vc::infra {

namespace {

QString text(const std::string& value) { return QString::fromStdString(value); }

const char* connectionName(app::ConnectionState state) {
    switch (state) {
        case app::ConnectionState::Disconnected: return "disconnected";
        case app::ConnectionState::Connecting: return "connecting";
        case app::ConnectionState::Connected: return "connected";
    }
    return "disconnected";
}

const char* stepName(domain::ChecklistStep step) {
    switch (step) {
        case domain::ChecklistStep::None: return "none";
        case domain::ChecklistStep::AwaitingResponse: return "awaitingResponse";
        case domain::ChecklistStep::Discrepancy: return "discrepancy";
    }
    return "none";
}

const char* kindName(app::LogEntry::Kind kind) {
    switch (kind) {
        case app::LogEntry::Kind::Event: return "event";
        case app::LogEntry::Kind::Speech: return "speech";
        case app::LogEntry::Kind::Info: return "info";
    }
    return "info";
}

}  // namespace

QJsonObject statusToJson(const app::CrewStatusView& status) {
    QJsonObject checklist;
    checklist["name"] = text(status.checklistName);
    checklist["item"] = text(status.checklistItem);
    checklist["step"] = QString::fromLatin1(stepName(status.checklistStep));

    QJsonArray done;
    for (const std::string& name : status.doneChecklists) done.append(text(name));

    QJsonObject briefings;
    briefings["takeoff"] = status.takeoffBriefingDone;
    briefings["approach"] = status.approachBriefingDone;
    // the briefing offered now: "takeoff", "approach" or ""
    briefings["available"] = status.takeoffBriefingAvailable    ? QStringLiteral("takeoff")
                             : status.approachBriefingAvailable ? QStringLiteral("approach")
                                                                : QString();

    // Last entries only, the most recent last
    QJsonArray log;
    const std::size_t count = status.log.size();
    const std::size_t first = count > static_cast<std::size_t>(kWebStatusMaxLogEntries)
                                  ? count - static_cast<std::size_t>(kWebStatusMaxLogEntries)
                                  : 0;
    for (std::size_t i = first; i < count; ++i) {
        const app::LogEntry& entry = status.log[i];
        QJsonObject item;
        item["time"] = static_cast<qint64>(entry.time);
        item["kind"] = QString::fromLatin1(kindName(entry.kind));
        item["text"] = text(entry.text);
        log.append(item);
    }

    QJsonObject preflight;
    preflight["remainingS"] = status.preflightRemainingS;
    preflight["durationS"] = status.preflightDurationS;
    preflight["accelerated"] = status.preflightAccelerated;

    QJsonObject json;
    json["connection"] = QString::fromLatin1(connectionName(status.connection));
    json["aircraft"] = text(status.aircraftTitle);
    json["moduleId"] = text(status.moduleId);
    json["module"] = text(status.moduleName);
    json["phase"] = QString::fromUtf8(domain::toString(status.phase).data(),
                                      static_cast<qsizetype>(domain::toString(status.phase).size()));
    json["nextAction"] = text(status.nextAction);
    json["primaryHint"] = text(status.primaryHint);
    json["checklist"] = checklist;
    json["doneChecklists"] = done;
    json["preflight"] = preflight;
    json["flowName"] = text(status.flowName);
    json["flowItem"] = text(status.flowItem);
    json["runningCheck"] = text(status.runningCheck);
    json["briefings"] = briefings;
    json["log"] = log;
    return json;
}

std::optional<domain::BriefingKind> briefingKindFromName(const QString& name) {
    if (name == QLatin1String("takeoff")) return domain::BriefingKind::Takeoff;
    if (name == QLatin1String("approach")) return domain::BriefingKind::Approach;
    return std::nullopt;
}

QJsonObject briefingToJson(domain::BriefingKind kind, const std::vector<app::BriefingField>& fields) {
    const bool takeoff = kind == domain::BriefingKind::Takeoff;
    QJsonArray list;
    for (const auto& field : fields) {
        QJsonObject item;
        item["key"] = text(field.key);
        item["label"] = text(field.label);
        item["value"] = text(field.defaultValue);
        switch (field.type) {
            case app::BriefingField::Type::Number:
                item["type"] = QStringLiteral("number");
                item["negative"] = field.allowNegative;
                break;
            case app::BriefingField::Type::Choice: {
                item["type"] = QStringLiteral("choice");
                QJsonArray choices;
                for (const auto& choice : field.choices) {
                    choices.append(text(choice));
                }
                item["choices"] = choices;
                break;
            }
            case app::BriefingField::Type::Text:
                item["type"] = QStringLiteral("text");
                break;
        }
        list.append(item);
    }
    QJsonObject json;
    json["kind"] = takeoff ? QStringLiteral("takeoff") : QStringLiteral("approach");
    json["title"] = takeoff ? QStringLiteral("Takeoff briefing") : QStringLiteral("Approach briefing");
    json["fields"] = list;
    return json;
}

domain::BriefingValues briefingValuesFromJson(const QJsonObject& json) {
    domain::BriefingValues values;
    for (auto it = json.begin(); it != json.end(); ++it) {
        if (it.value().isString()) {
            values[it.key().toStdString()] = it.value().toString().trimmed().toStdString();
        }
    }
    return values;
}

}  // namespace vc::infra
