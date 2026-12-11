#include "FenixGateway.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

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
            "virtual_purser_cabin_lights_control_enabled", "virtual_purser_fap_control_enabled",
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

QByteArray FenixGateway::settingBody(const QString& key, bool value) {
    // UNVERIFIED against the gateway schema: the value is sent as text
    return body("mutation ($key: String!, $value: String!) { settings { setSetting(setSetting: {key: $key, value: $value, "
                "persist: false}) { success } } }",
                QJsonObject{{"key", key}, {"value", value ? "true" : "false"}});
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

void FenixGateway::post(const QByteArray& payload, std::function<void(const QByteArray&)> onBody) {
    QNetworkRequest request{QUrl(endpoint_)};
    request.setTransferTimeout(TIMEOUT_MS);
    // bare application/json, as the EFB of the Fenix sends it
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply* reply = network_.post(request, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply, onBody = std::move(onBody)]() {
        const QByteArray answer = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        if (failed) {
            onNetworkFailure();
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

void FenixGateway::setVirtualPurserEnabled(bool enabled) {
    // session only (persist: false): the settings the user saved in the Fenix are never changed
    for (const QString& key : virtualPurserSettings()) {
        post(settingBody(key, enabled), [](const QByteArray&) {});
    }
}

}  // namespace vc::infra
