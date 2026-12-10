#pragma once

#include <QNetworkAccessManager>
#include <QObject>

#include "application/ports/FlightPlanPort.h"

namespace vc::infra {

/**
 * Fetches the latest OFP of a SimBrief user: GET https://www.simbrief.com/api/xml.fetcher.php?username=...&json=1.
 * Nothing but the username is sent. Asynchronous on the Qt event loop (the thread that owns the object), timeout 10 s,
 * no retry. `done` is called once, also on failure.
 */
class SimBriefClient final : public QObject, public app::FlightPlanPort {
public:
    static constexpr int TIMEOUT_MS = 10000;

    /** `endpoint` is replaced by the tests with a local server */
    explicit SimBriefClient(QString endpoint = defaultEndpoint(), QObject* parent = nullptr);

    void fetchLatest(const std::string& username, std::function<void(app::FlightPlanResult)> done) override;

    static QString defaultEndpoint() { return QStringLiteral("https://www.simbrief.com/api/xml.fetcher.php"); }

private:
    QString endpoint_;
    QNetworkAccessManager network_;
};

}  // namespace vc::infra
