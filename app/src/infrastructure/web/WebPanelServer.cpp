#include "WebPanelServer.h"

#include <QHostAddress>
#include <QHttpHeaders>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonDocument>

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

    server_.route("/api/status", Method::Get, [this] {
        const QByteArray body = QJsonDocument(statusToJson(queries_.status())).toJson(QJsonDocument::Compact);
        return QHttpServerResponse("application/json", body);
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
    command("/api/reset", [this] { commands_.resetFlight(); });

    // The toolbar panel (another origin) probes /api/status with an XMLHttpRequest; localhost only, no secrets
    server_.addAfterRequestHandler(this, [](const QHttpServerRequest&, QHttpServerResponse& response) {
        QHttpHeaders headers = response.headers();
        headers.append("Access-Control-Allow-Origin", "*");
        headers.append("Cache-Control", "no-store");
        response.setHeaders(std::move(headers));
    });
}

}  // namespace vc::infra
