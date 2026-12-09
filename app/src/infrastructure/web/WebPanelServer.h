#pragma once

#include <QHttpServer>
#include <QObject>
#include <QTcpServer>

#include "application/CrewCommands.h"

namespace vc::infra {

/**
 * HTTP server of the compact panel shown in the toolbar of MSFS (an iframe in Coherent GT). Listens on localhost only.
 * Driving adapter: it sends commands to the crew and serves its read model.
 *
 *   GET  /                  the panel page
 *   GET  /api/status        read model as JSON (see statusToJson)
 *   POST /api/primary       press the primary button
 *   POST /api/secondary     press the secondary button
 *   POST /api/start-flight  start the flight (cockpit preparation)
 *   POST /api/reset         reset the flight
 *   POST /api/accelerate    speed up the preflight countdown, or back to normal
 *   POST /api/phase/previous  force the previous phase of the SOP
 *   POST /api/phase/next      force the next phase of the SOP
 *   POST /api/show-window   show the window of the application
 *   GET  /api/loadsheet     the load sheet and its signature (see loadSheetToJson)
 *   POST /api/loadsheet/sign  the captain signs, {"name": "..."}
 *   POST /api/loadsheet/open  open the load sheet window of the simulator again (L:VCREW_LOADSHEET_REQ)
 *   GET  /api/briefing/<k>  fields of the briefing k (takeoff, approach) with their default values
 *   POST /api/briefing/<k>  perform the briefing k with the values of the form, {"key": "value"}
 */
class WebPanelServer : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 kDefaultPort = 47820;

    WebPanelServer(app::CrewCommands& commands, app::CrewQueries& queries, QObject* parent = nullptr);

    /** Starts listening on 127.0.0.1. Port 0 picks a free port. Returns false if the port is taken. */
    bool listen(quint16 port = kDefaultPort);
    /** Port actually used, 0 if not listening */
    [[nodiscard]] quint16 port() const;

private:
    void setupRoutes();

    app::CrewCommands& commands_;
    app::CrewQueries& queries_;
    QHttpServer server_;
    QTcpServer* tcpServer_ = nullptr;
};

}  // namespace vc::infra
