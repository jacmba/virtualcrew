#include "WebPanelServer.h"

#include <QHostAddress>
#include <QHttpHeaders>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include "WebPanelPage.h"
#include "WebStatusJson.h"

namespace vc::infra {

WebPanelServer::WebPanelServer(app::CrewCommands& commands, app::CrewQueries& queries, QObject* parent)
    : QObject(parent), commands_(commands), queries_(queries) {
    setupRoutes();
}

bool WebPanelServer::listen(quint16 port) {
    if (tcpServer_ != nullptr) return true;
    auto* tcp = new QTcpServer(this);
    if (!tcp->listen(QHostAddress::LocalHost, port) || !server_.bind(tcp)) {
        delete tcp;
        return false;
    }
    tcpServer_ = tcp;
    return true;
}

quint16 WebPanelServer::port() const { return tcpServer_ != nullptr ? tcpServer_->serverPort() : 0; }

void WebPanelServer::setupRoutes() {
    using Method = QHttpServerRequest::Method;

    // The load sheet window is a Coherent page (another origin) that POSTs JSON to localhost. Browsers send an OPTIONS
    // preflight first; without it Sign fails with "The Virtual Crew application does not answer".
    const auto allowCorsPreflight = [] {
        return QHttpServerResponse(QHttpServerResponse::StatusCode::NoContent);
    };

    server_.route("/", Method::Get, [] {
        QHttpServerResponse response("text/html; charset=utf-8", panelPageHtml());
        return response;
    });

    server_.route("/favicon.png", Method::Get, [] {
        QFile file(QStringLiteral(":/web/favicon.png"));
        const QByteArray body = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        return QHttpServerResponse("image/png", body);
    });

    server_.route("/api/status", Method::Get, [this] {
        const QByteArray body = QJsonDocument(statusToJson(queries_.status())).toJson(QJsonDocument::Compact);
        return QHttpServerResponse("application/json", body);
    });

    // Briefing form: fields of the active aircraft with their default values (e.g. from the FMC)
    server_.route("/api/briefing/<arg>", Method::Get, [this](const QString& name) {
        const auto kind = briefingKindFromName(name);
        if (!kind) return QHttpServerResponse(QHttpServerResponse::StatusCode::NotFound);
        const QJsonObject json = briefingToJson(*kind, queries_.briefingFields(*kind));
        return QHttpServerResponse("application/json", QJsonDocument(json).toJson(QJsonDocument::Compact));
    });
    // Performs the briefing with the values of the form, a JSON object {"key": "value"}
    server_.route("/api/briefing/<arg>", Method::Post, [this](const QString& name, const QHttpServerRequest& request) {
        const auto kind = briefingKindFromName(name);
        if (!kind) return QHttpServerResponse(QHttpServerResponse::StatusCode::NotFound);
        const QJsonDocument body = QJsonDocument::fromJson(request.body());
        if (!body.isObject()) return QHttpServerResponse(QHttpServerResponse::StatusCode::BadRequest);
        commands_.performBriefing(*kind, briefingValuesFromJson(body.object()));
        return QHttpServerResponse("application/json", QByteArrayLiteral("{\"ok\":true}"));
    });
    server_.route("/api/briefing/<arg>", Method::Options, [allowCorsPreflight](const QString&) { return allowCorsPreflight(); });
    // What the captain typed or chose in the open form so far (the fields he touched only), {"key": "value"}: a briefing
    // said aloud does not overwrite it. An empty object clears it (the form was closed)
    server_.route("/api/briefing/<arg>/draft", Method::Post, [this](const QString& name, const QHttpServerRequest& request) {
        const auto kind = briefingKindFromName(name);
        if (!kind) return QHttpServerResponse(QHttpServerResponse::StatusCode::NotFound);
        const QJsonDocument body = QJsonDocument::fromJson(request.body());
        if (!body.isObject()) return QHttpServerResponse(QHttpServerResponse::StatusCode::BadRequest);
        commands_.setBriefingDraft(*kind, briefingValuesFromJson(body.object()));
        return QHttpServerResponse("application/json", QByteArrayLiteral("{\"ok\":true}"));
    });
    server_.route("/api/briefing/<arg>/draft", Method::Options, [allowCorsPreflight](const QString&) { return allowCorsPreflight(); });

    // The load sheet the dispatcher brought and its signature (window in the simulator, EFB)
    server_.route("/api/loadsheet", Method::Get, [this] {
        const QByteArray body = QJsonDocument(loadSheetToJson(queries_.loadSheet())).toJson(QJsonDocument::Compact);
        return QHttpServerResponse("application/json", body);
    });
    // The captain signs with his name: {"name": "..."}
    server_.route("/api/loadsheet/sign", Method::Post, [this](const QHttpServerRequest& request) {
        const QJsonDocument body = QJsonDocument::fromJson(request.body());
        if (!body.isObject()) return QHttpServerResponse(QHttpServerResponse::StatusCode::BadRequest);
        commands_.signLoadSheet(body.object()["name"].toString().toStdString());
        return QHttpServerResponse("application/json", QByteArrayLiteral("{\"ok\":true}"));
    });
    server_.route("/api/loadsheet/sign", Method::Options, allowCorsPreflight);

    // Focus of a briefing input of the page: {"focused": bool, "numeric": bool}
    server_.route("/api/input-focus", Method::Post, [this](const QHttpServerRequest& request) {
        const QJsonDocument body = QJsonDocument::fromJson(request.body());
        if (!body.isObject()) return QHttpServerResponse(QHttpServerResponse::StatusCode::BadRequest);
        const QJsonObject json = body.object();
        commands_.setInputFocus(json["focused"].toBool(), json["numeric"].toBool());
        return QHttpServerResponse("application/json", QByteArrayLiteral("{\"ok\":true}"));
    });
    server_.route("/api/input-focus", Method::Options, allowCorsPreflight);

    // Commands are only queued by the crew, the outcome is visible in the next status
    const auto command = [this, allowCorsPreflight](const char* path, auto action) {
        server_.route(path, Method::Post, [action] {
            action();
            return QHttpServerResponse("application/json", QByteArrayLiteral("{\"ok\":true}"));
        });
        server_.route(path, Method::Options, allowCorsPreflight);
    };
    command("/api/primary", [this] { commands_.pressPrimary(); });
    command("/api/secondary", [this] { commands_.pressSecondary(); });
    command("/api/start-flight", [this] { commands_.startFlight(); });
    command("/api/accelerate", [this] { commands_.togglePreflightAcceleration(); });
    command("/api/phase/previous", [this] { commands_.previousPhase(); });
    command("/api/phase/next", [this] { commands_.nextPhase(); });
    command("/api/reset", [this] { commands_.resetFlight(); });
    command("/api/loadsheet/open", [this] { commands_.openLoadSheet(); });
    command("/api/show-window", [this] { commands_.showWindow(); });

    // The toolbar / load sheet panels (another origin) talk to localhost; no secrets
    server_.addAfterRequestHandler(this, [](const QHttpServerRequest&, QHttpServerResponse& response) {
        QHttpHeaders headers = response.headers();
        headers.append("Access-Control-Allow-Origin", "*");
        headers.append("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        headers.append("Access-Control-Allow-Headers", "Content-Type");
        headers.append("Cache-Control", "no-store");
        response.setHeaders(std::move(headers));
    });
}

}  // namespace vc::infra
