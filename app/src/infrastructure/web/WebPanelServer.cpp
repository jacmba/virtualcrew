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

    // Focus of a briefing input of the page: {"focused": bool, "numeric": bool}
    server_.route("/api/input-focus", Method::Post, [this](const QHttpServerRequest& request) {
        const QJsonDocument body = QJsonDocument::fromJson(request.body());
        if (!body.isObject()) return QHttpServerResponse(QHttpServerResponse::StatusCode::BadRequest);
        const QJsonObject json = body.object();
        commands_.setInputFocus(json["focused"].toBool(), json["numeric"].toBool());
        return QHttpServerResponse("application/json", QByteArrayLiteral("{\"ok\":true}"));
    });

    // Commands are only queued by the crew, the outcome is visible in the next status
    const auto command = [this](const char* path, auto action) {
        server_.route(path, Method::Post, [action] {
            action();
            return QHttpServerResponse("application/json", QByteArrayLiteral("{\"ok\":true}"));
        });
    };
    command("/api/primary", [this] { commands_.pressPrimary(); });
    command("/api/secondary", [this] { commands_.pressSecondary(); });
    command("/api/start-flight", [this] { commands_.startFlight(); });
    command("/api/accelerate", [this] { commands_.togglePreflightAcceleration(); });
    command("/api/phase/previous", [this] { commands_.previousPhase(); });
    command("/api/phase/next", [this] { commands_.nextPhase(); });
    command("/api/reset", [this] { commands_.resetFlight(); });
    command("/api/show-window", [this] { commands_.showWindow(); });

    // The toolbar panel (another origin) probes /api/status with an XMLHttpRequest; localhost only, no secrets
    server_.addAfterRequestHandler(this, [](const QHttpServerRequest&, QHttpServerResponse& response) {
        QHttpHeaders headers = response.headers();
        headers.append("Access-Control-Allow-Origin", "*");
        headers.append("Cache-Control", "no-store");
        response.setHeaders(std::move(headers));
    });
}

}  // namespace vc::infra
