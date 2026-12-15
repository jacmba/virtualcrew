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
    QJsonObject loadSheet;
    loadSheet["available"] = status.loadSheetAvailable;
    loadSheet["signed"] = status.loadSheetSigned;
    json["loadSheet"] = loadSheet;
    // voice recognition: shown only when the operation mode is "Voice recognition"
    QJsonObject voice;
    voice["enabled"] = status.voice.enabled;
    voice["available"] = status.voice.available;
    voice["reason"] = text(status.voice.unavailableReason);
    voice["hardMuted"] = status.voice.hardMuted;
    voice["softMuted"] = status.voice.softMuted;
    voice["muted"] = status.voice.muted();
    voice["listening"] = status.voice.listening();
    QJsonArray say;
    for (const std::string& phrase : status.voice.say) say.append(text(phrase));
    voice["say"] = say;
    voice["micProblem"] = text(status.voice.microphoneProblemText());
    // a briefing said by the captain: "dictating" until "any questions", then "waiting" for "briefing complete"
    voice["briefing"] = status.voice.briefingStage == app::VoiceStatus::BriefingStage::Dictating            ? "dictating"
                        : status.voice.briefingStage == app::VoiceStatus::BriefingStage::AwaitingCompletion ? "waiting"
                                                                                                              : "";
    voice["briefingName"] = text(status.voice.briefingName);
    json["voice"] = voice;
    json["log"] = log;
    return json;
}

namespace {

QJsonValue number(const std::optional<double>& value) {
    return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}

QJsonValue integer(const std::optional<int>& value) {
    return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}

QJsonValue string(const std::optional<std::string>& value) {
    return value ? QJsonValue(text(*value)) : QJsonValue(QJsonValue::Null);
}

QJsonArray zones(const std::vector<domain::LoadSheetZone>& list) {
    QJsonArray array;
    for (const auto& zone : list) {
        QJsonObject item;
        item["name"] = text(zone.name);
        item["weight"] = zone.weightKg;
        item["pax"] = zone.pax;
        array.append(item);
    }
    return array;
}

}  // namespace

QJsonObject loadSheetToJson(const std::optional<app::LoadSheetRecord>& record) {
    QJsonObject json;
    json["available"] = record.has_value();
    if (!record) {
        return json;
    }
    const domain::LoadSheet& s = record->sheet;
    QJsonObject sheet;
    sheet["registration"] = string(s.registration);
    sheet["airline"] = string(s.airline);
    sheet["flightNumber"] = string(s.flightNumber);
    sheet["aircraftType"] = text(s.aircraftType);
    sheet["year"] = integer(s.year);
    sheet["month"] = integer(s.month);
    sheet["day"] = integer(s.day);
    sheet["zuluMinutes"] = integer(s.zuluMinutes);
    sheet["dow"] = number(s.dow);
    sheet["pax"] = integer(s.pax);
    sheet["paxWeight"] = number(s.paxWeight);
    sheet["cargo"] = number(s.cargo);
    sheet["trafficLoad"] = number(s.trafficLoad);
    sheet["zfw"] = number(s.zfw);
    sheet["maxZfw"] = number(s.maxZfw);
    sheet["fuel"] = number(s.fuel);
    sheet["tow"] = number(s.tow);
    sheet["maxTow"] = number(s.maxTow);
    sheet["tripFuel"] = number(s.tripFuel);
    sheet["law"] = number(s.law);
    sheet["maxLaw"] = number(s.maxLaw);
    sheet["underload"] = number(s.underload);
    sheet["limitingWeight"] = text(s.limitingWeight);
    sheet["macTow"] = number(s.macTow);
    sheet["macZfw"] = number(s.macZfw);
    sheet["stabTrim"] = number(s.stabTrim);
    sheet["paxZones"] = zones(s.paxZones);
    sheet["cargoZones"] = zones(s.cargoZones);
    json["sheet"] = sheet;
    json["signed"] = record->signedByCaptain;
    json["captain"] = text(record->captain);
    json["signedAtMs"] = static_cast<qint64>(record->signedAtMs);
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
        item["typed"] = field.typed;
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
