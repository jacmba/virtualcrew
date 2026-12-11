#pragma once

#include <functional>

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <optional>

#include "application/ports/CabinPanelPort.h"

namespace vc::infra {

/**
 * The cabin panel of the Fenix A32X through the GraphQL gateway of the aircraft (POST http://127.0.0.1:8083/graphql, JSON
 * body {"query", "variables"}). The queries follow the way the community project msfs-blind-assist (GPL-3.0,
 * github.com/oasis1701/msfs-blind-assist, FenixCabin*.cs and FenixData*.cs) talks to the gateway: data references are read
 * with aliased `dataRef(name:)` fields and written with `writeBool`. The gateway is undocumented by Fenix and the CABIN READY
 * button is only writable while `available` is true, so a request is retried a few times while it is not.
 *
 * Asynchronous on the Qt event loop of the owner, every request has a timeout, nothing is ever waited for. When the gateway
 * cannot be reached (the Fenix is not running, the EFB service is off) one warning is logged, and again only after a
 * request has worked in between.
 */
class FenixGateway final : public QObject, public app::CabinPanelPort {
public:
    static constexpr int TIMEOUT_MS = 3000;
    /** CABIN READY not available yet: asked again this often, this many times */
    static constexpr int RETRY_MS = 3000;
    static constexpr int MAX_RETRIES = 20;

    /** `endpoint` is replaced by the tests with a local server */
    explicit FenixGateway(QString endpoint = defaultEndpoint(), QObject* parent = nullptr);

    void setCabinReady(bool ready) override;
    void setVirtualPurserEnabled(bool enabled) override;

    static QString defaultEndpoint() { return QStringLiteral("http://127.0.0.1:8083/graphql"); }

    // --- the documents of the gateway (public for the tests) ---------------------------------------------------------
    /** Data reference of the CABIN READY button of the FAP and of its availability */
    static constexpr const char* CABIN_READY = "aircraft.communication.cids.cabinReady";
    static constexpr const char* CABIN_READY_AVAILABLE = "aircraft.communication.cids.cabinReady.available";
    /** Settings of the virtual purser of the Fenix, set (for this session only) by setVirtualPurserEnabled */
    static QStringList virtualPurserSettings();

    /** Query reading the data references, aliased r0, r1... in the order given */
    static QByteArray readBody(const QStringList& names);
    /** Mutation writing a boolean data reference */
    static QByteArray writeBoolBody(const QString& name, bool value);
    /** Mutation changing a Fenix setting without saving it (`persist: false`); the value is the text "true" or "false" */
    static QByteArray settingBody(const QString& key, bool value);

    struct CabinState {
        bool ready = false;
        bool available = false;
    };
    /** The answer to readBody({CABIN_READY, CABIN_READY_AVAILABLE}); nullopt if it is not understood */
    static std::optional<CabinState> parseCabinState(const QByteArray& response);
    /** The mutation answered without GraphQL errors */
    static bool parseWriteSucceeded(const QByteArray& response);

private:
    void sync();
    void post(const QByteArray& body, std::function<void(const QByteArray&)> onBody);
    void onNetworkFailure();

    QString endpoint_;
    QNetworkAccessManager network_;
    QTimer retry_;
    bool wanted_ = false;
    bool pending_ = false;   // a state is wanted and not confirmed yet
    bool inFlight_ = false;
    bool resync_ = false;
    int retries_ = 0;
    bool warned_ = false;
};

}  // namespace vc::infra
