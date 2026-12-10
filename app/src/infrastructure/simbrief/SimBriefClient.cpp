#include "SimBriefClient.h"

#include <QDateTime>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

#include "SimBriefParser.h"

namespace vc::infra {

SimBriefClient::SimBriefClient(QString endpoint, QObject* parent) : QObject(parent), endpoint_(std::move(endpoint)) {}

void SimBriefClient::fetchLatest(const std::string& username, std::function<void(app::FlightPlanResult)> done) {
    QUrl url(endpoint_);
    QUrlQuery query;
    query.addQueryItem("username", QString::fromStdString(username));  // percent-encoded by QUrlQuery on toString
    query.addQueryItem("json", "1");
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setTransferTimeout(TIMEOUT_MS);
    request.setHeader(QNetworkRequest::UserAgentHeader, "VirtualCrew");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply* reply = network_.get(request);
    QObject::connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)]() {
        // SimBrief answers an unknown user with HTTP 400 and a JSON body: the body tells more than the status
        const QByteArray body = reply->readAll();
        app::FlightPlanResult result;
        if (reply->error() != QNetworkReply::NoError && body.isEmpty()) {
            result.error = reply->error() == QNetworkReply::OperationCanceledError ||
                                   reply->error() == QNetworkReply::TimeoutError
                               ? "timeout"
                               : "network error " + std::to_string(static_cast<int>(reply->error()));  // no errorString: it may carry the URL
        } else {
            result = parseSimBriefOfp(body);
        }
        result.receivedAtUnix = QDateTime::currentSecsSinceEpoch();
        reply->deleteLater();
        done(std::move(result));
    });
}

}  // namespace vc::infra
