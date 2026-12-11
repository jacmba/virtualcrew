#include "FenixGateway.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include <memory>

namespace vc::infra {

namespace {

/** A JSON value as a boolean: true, 1 or "true" */
std::optional<bool> asBool(const QJsonValue& value) {
    if (value.isBool()) {
        return value.toBool();
    }
    if (value.isDouble()) {
        return value.toDouble() != 0.0;
    }
    if (value.isString()) {
        const QString text = value.toString().toLower();
        if (text == "true" || text == "1") {
            return true;
        }
        if (text == "false" || text == "0") {
            return false;
        }
    }
    return std::nullopt;
}

QByteArray body(const QString& query, const QJsonObject& variables = {}) {
    QJsonObject root{{"query", query}};
    if (!variables.isEmpty()) {
        root["variables"] = variables;
    }
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

}  // namespace

FenixGateway::FenixGateway(QString endpoint, QObject* parent) : QObject(parent), endpoint_(std::move(endpoint)) {
    retry_.setSingleShot(true);
    retry_.setInterval(RETRY_MS);
    connect(&retry_, &QTimer::timeout, this, [this] { sync(); });
}

QStringList FenixGateway::virtualPurserSettings() {
    return {"virtual_purser_announcements_enabled", "virtual_purser_doors_arming_enabled",
            // the cabin lights stay with the purser: Virtual Crew does not drive them
            "virtual_purser_fap_control_enabled",
            "cabin_ready_call_enabled"};
}

QByteArray FenixGateway::readBody(const QStringList& names) {
    QString query = "query { dataRef { ";
    for (int i = 0; i < names.size(); ++i) {
        // the names are ours (constants), never user text; quotes would be escaped all the same
        QString escaped = names[i];
        escaped.replace('\\', "\\\\").replace('"', "\\\"");
        query += QString("r%1: dataRef(name: \"%2\") { value } ").arg(i).arg(escaped);
    }
    query += "} }";
    return body(query);
}

QByteArray FenixGateway::writeBoolBody(const QString& name, bool value) {
    return body("mutation ($name: String!, $value: Boolean!) { dataRef { writeBool(name: $name, value: $value) } }",
                QJsonObject{{"name", name}, {"value", value}});
}

QByteArray FenixGateway::settingsBody() {
    // as FenixDataQueries.SettingsQuery of msfs-blind-assist (the rows of the settings page of the EFB)
    return body("query { settings { softwareVersion state { settings { key category value possibleValues source type "
                "writable } } } }");
}

QByteArray FenixGateway::settingBody(const QString& key, bool value) {
    // as FenixOptionEdits of msfs-blind-assist: the mutation of the EFB, the value always a text, persist false = session
    return body("mutation SetSetting($setSetting: SetSettingInput!) { settings { setSetting(setSetting: $setSetting) { "
                "success } } }",
                QJsonObject{{"setSetting", QJsonObject{{"key", key}, {"value", value ? "true" : "false"}, {"persist", false}}}});
}

std::optional<std::vector<app::PurserSetting>> FenixGateway::parsePurserSettings(const QByteArray& response) {
    const auto document = QJsonDocument::fromJson(response);
    const auto rows = document.object().value("data").toObject().value("settings").toObject().value("state").toObject()
                          .value("settings");
    if (!rows.isArray() || rows.toArray().isEmpty()) {
        return std::nullopt;
    }
    const QStringList wanted = virtualPurserSettings();
    std::vector<app::PurserSetting> found;
    for (const auto& item : rows.toArray()) {
        const auto row = item.toObject();
        const QString key = row.value("key").toString();
        if (!wanted.contains(key)) {
            continue;
        }
        if (const auto on = asBool(row.value("value"))) {
            found.push_back({key.toStdString(), *on});
        }
    }
    return found;
}

bool FenixGateway::parseSettingSucceeded(const QByteArray& response) {
    const auto document = QJsonDocument::fromJson(response);
    return !document.object().contains("errors") &&
           document.object().value("data").toObject().value("settings").toObject().value("setSetting").toObject()
               .value("success").toBool(false);
}

std::optional<FenixGateway::CabinState> FenixGateway::parseCabinState(const QByteArray& response) {
    const auto document = QJsonDocument::fromJson(response);
    const auto data = document.object().value("data").toObject().value("dataRef").toObject();
    const auto ready = asBool(data.value("r0").toObject().value("value"));
    const auto available = asBool(data.value("r1").toObject().value("value"));
    if (!ready || !available) {
        return std::nullopt;
    }
    return CabinState{*ready, *available};
}

bool FenixGateway::parseWriteSucceeded(const QByteArray& response) {
    const auto document = QJsonDocument::fromJson(response);
    return document.isObject() && document.object().contains("data") && !document.object().contains("errors");
}

QNetworkRequest FenixGateway::request() const {
    QNetworkRequest request{QUrl(endpoint_)};
    request.setTransferTimeout(TIMEOUT_MS);
    // bare application/json, as the EFB of the Fenix sends it
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    return request;
}

void FenixGateway::post(const QByteArray& payload, std::function<void(const QByteArray&)> onBody,
                        std::function<void()> onFailure) {
    QNetworkReply* reply = network_.post(request(), payload);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, onBody = std::move(onBody), onFailure = std::move(onFailure)]() {
        const QByteArray answer = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        if (failed) {
            if (onFailure) {
                onFailure();
            } else {
                onNetworkFailure();
            }
            return;
        }
        warned_ = false;
        onBody(answer);
    });
}

void FenixGateway::onNetworkFailure() {
    inFlight_ = false;
    resync_ = false;
    if (!warned_) {
        warned_ = true;
        qWarning("Fenix gateway (127.0.0.1:8083) not reachable: the cabin panel of the Fenix is not driven");
    }
}

void FenixGateway::setCabinReady(bool ready) {
    wanted_ = ready;
    pending_ = true;
    retries_ = 0;
    retry_.stop();
    if (inFlight_) {
        resync_ = true;
        return;
    }
    sync();
}

void FenixGateway::sync() {
    if (!pending_ || inFlight_) {
        return;
    }
    inFlight_ = true;
    post(readBody({CABIN_READY, CABIN_READY_AVAILABLE}), [this](const QByteArray& answer) {
        inFlight_ = false;
        if (resync_) {
            resync_ = false;
            sync();
            return;
        }
        const auto state = parseCabinState(answer);
        if (!state) {
            qWarning("Fenix gateway: the CABIN READY state was not understood");
            pending_ = false;
            return;
        }
        if (state->ready == wanted_) {
            pending_ = false;
            return;
        }
        if (!state->available) {
            // the button only answers while the cabin systems are powered: asked again in a few seconds
            if (++retries_ <= MAX_RETRIES) {
                retry_.start();
            } else {
                pending_ = false;
            }
            return;
        }
        inFlight_ = true;
        post(writeBoolBody(CABIN_READY, wanted_), [this](const QByteArray& written) {
            inFlight_ = false;
            pending_ = false;
            if (!parseWriteSucceeded(written)) {
                qWarning("Fenix gateway: writing CABIN READY failed");
            }
            if (resync_) {
                resync_ = false;
                pending_ = true;
                sync();
            }
        });
    });
}

void FenixGateway::readVirtualPurser(ReadDone done) {
    post(
        settingsBody(), [done](const QByteArray& answer) { done(parsePurserSettings(answer)); },
        [done] { done(std::nullopt); });
}

void FenixGateway::writeVirtualPurser(std::vector<app::PurserSetting> settings, WriteDone done) {
    if (settings.empty()) {
        done(true);
        return;
    }
    // session only (persist: false): the settings the user saved in the Fenix are never changed. One request each, together
    struct Batch {
        std::size_t pending = 0;
        bool ok = true;
        WriteDone done;
    };
    auto batch = std::make_shared<Batch>();
    batch->pending = settings.size();
    batch->done = std::move(done);
    const auto finish = [batch](bool ok) {
        batch->ok = batch->ok && ok;
        if (--batch->pending == 0) {
            batch->done(batch->ok);
        }
    };
    for (const auto& setting : settings) {
        post(
            settingBody(QString::fromStdString(setting.key), setting.on),
            [finish](const QByteArray& answer) { finish(parseSettingSucceeded(answer)); }, [finish] { finish(false); });
    }
}

bool FenixGateway::writeVirtualPurserBlocking(const std::vector<app::PurserSetting>& settings, int timeoutMs) {
    // the application is closing: a local event loop waits for the answers, up to the timeout, then gives up
    struct Pending {
        QNetworkReply* reply = nullptr;
        bool finished = false;
    };
    std::vector<Pending> requests(settings.size());
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    std::size_t open = settings.size();
    bool ok = true;
    for (std::size_t i = 0; i < settings.size(); ++i) {
        const QByteArray payload = settingBody(QString::fromStdString(settings[i].key), settings[i].on);
        QNetworkReply* reply = network_.post(request(), payload);
        requests[i].reply = reply;
        QObject::connect(reply, &QNetworkReply::finished, &loop, [&, i, reply] {
            requests[i].finished = true;
            ok = ok && reply->error() == QNetworkReply::NoError && parseSettingSucceeded(reply->readAll());
            if (--open == 0) {
                loop.quit();
            }
        });
    }
    if (open > 0) {
        timeout.start(timeoutMs);
        loop.exec();
    }
    const bool complete = open == 0;
    for (auto& request : requests) {
        if (!request.finished) {
            request.reply->disconnect();
            request.reply->abort();
        }
        request.reply->deleteLater();
    }
    return complete && ok;
}

}  // namespace vc::infra
