#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#include "infrastructure/web/WebPanelServer.h"
#include "infrastructure/web/WebStatusJson.h"

using namespace vc;

namespace {

QCoreApplication& ensureApp() {
    static int argc = 1;
    static char name[] = "vc_qt_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication instance(argc, argv);
    return instance;
}

app::CrewStatusView sampleStatus() {
    app::CrewStatusView s;
    s.connection = app::ConnectionState::Connected;
    s.aircraftTitle = "Boeing 737 MAX 8";
    s.moduleId = "b38m";
    s.moduleName = "737 MAX 8";
    s.phase = domain::FlightPhase::Taxi;
    s.nextAction = "TAXI checklist";
    s.primaryHint = "Respond";
    s.checklistName = "Taxi";
    s.checklistItem = "Flight controls";
    s.checklistStep = domain::ChecklistStep::Discrepancy;
    s.doneChecklists = {"Before start"};
    s.preflightRemainingS = 754;
    s.preflightDurationS = 1800;
    s.preflightAccelerated = true;
    s.flowName = "Exterior inspection";
    s.flowItem = "Flaps";
    s.runningCheck = "Fuel";
    s.takeoffBriefingDone = true;
    return s;
}

class FakeCrew : public app::CrewCommands, public app::CrewQueries {
public:
    void pressPrimary() override { ++primary; }
    void pressSecondary() override { ++secondary; }
    void startFlight() override { ++start; }
    void performBriefing(domain::BriefingKind, domain::BriefingValues) override {}
    void togglePreflightAcceleration() override { ++accelerate; }
    void resetFlight() override { ++reset; }
    void updateSettings(app::Settings) override {}
    void runTestAction(const std::string&) override {}

    const app::CrewStatusView& status() const override { return view; }
    const app::Settings& settings() const override { return settingsValue; }
    const app::AircraftRegistry& aircraftModules() const override { return registry; }
    std::vector<app::TestAction> testActions() const override { return {}; }
    std::vector<app::BriefingField> briefingFields(domain::BriefingKind) const override { return {}; }
    void addObserver(app::StatusObserver*) override {}
    void removeObserver(app::StatusObserver*) override {}

    app::CrewStatusView view = sampleStatus();
    app::Settings settingsValue;
    app::AircraftRegistry registry;
    int primary = 0, secondary = 0, start = 0, reset = 0, accelerate = 0;
};

struct Response {
    int status = 0;
    QByteArray body;
    QByteArray cors;
};

Response send(QNetworkAccessManager& nam, const QUrl& url, bool post) {
    nam.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest request(url);
    QNetworkReply* reply = post ? nam.post(request, QByteArray()) : nam.get(request);
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    Response r;
    r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    r.body = reply->readAll();
    r.cors = reply->rawHeader("Access-Control-Allow-Origin");
    if (reply->error() != QNetworkReply::NoError) ADD_FAILURE() << reply->errorString().toStdString();
    reply->deleteLater();
    return r;
}

}  // namespace

TEST(WebStatusJson, SerialisesTheReadModel) {
    const QJsonObject json = infra::statusToJson(sampleStatus());
    EXPECT_EQ(json["connection"].toString(), "connected");
    EXPECT_EQ(json["aircraft"].toString(), "Boeing 737 MAX 8");
    EXPECT_EQ(json["module"].toString(), "737 MAX 8");
    EXPECT_EQ(json["phase"].toString().toStdString(), std::string(domain::toString(domain::FlightPhase::Taxi)));
    EXPECT_EQ(json["nextAction"].toString(), "TAXI checklist");
    EXPECT_EQ(json["primaryHint"].toString(), "Respond");
    EXPECT_EQ(json["checklist"].toObject()["name"].toString(), "Taxi");
    EXPECT_EQ(json["checklist"].toObject()["item"].toString(), "Flight controls");
    EXPECT_EQ(json["checklist"].toObject()["step"].toString(), "discrepancy");
    EXPECT_EQ(json["doneChecklists"].toArray().size(), 1);
    EXPECT_EQ(json["flowName"].toString(), "Exterior inspection");
    EXPECT_EQ(json["preflight"].toObject()["remainingS"].toInt(), 754);
    EXPECT_EQ(json["preflight"].toObject()["durationS"].toInt(), 1800);
    EXPECT_TRUE(json["preflight"].toObject()["accelerated"].toBool());
    EXPECT_EQ(json["flowItem"].toString(), "Flaps");
    EXPECT_EQ(json["runningCheck"].toString(), "Fuel");
    EXPECT_TRUE(json["briefings"].toObject()["takeoff"].toBool());
    EXPECT_FALSE(json["briefings"].toObject()["approach"].toBool());
}

TEST(WebStatusJson, KeepsTheLast20LogEntriesMostRecentLast) {
    app::CrewStatusView s;
    for (int i = 0; i < 30; ++i) {
        s.log.push_back({i, app::LogEntry::Kind::Speech, "line " + std::to_string(i)});
    }
    const QJsonArray log = infra::statusToJson(s)["log"].toArray();
    ASSERT_EQ(log.size(), 20);
    EXPECT_EQ(log.first().toObject()["text"].toString(), "line 10");
    EXPECT_EQ(log.last().toObject()["text"].toString(), "line 29");
    EXPECT_EQ(log.last().toObject()["kind"].toString(), "speech");
}

TEST(WebPanelServer, ServesPageStatusAndCommands) {
    ensureApp();
    FakeCrew crew;
    infra::WebPanelServer server(crew, crew);
    ASSERT_TRUE(server.listen(0));
    ASSERT_NE(server.port(), 0);
    const QString base = QString("http://127.0.0.1:%1").arg(server.port());

    QNetworkAccessManager nam;
    const Response page = send(nam, QUrl(base + "/"), false);
    EXPECT_EQ(page.status, 200);
    EXPECT_TRUE(page.body.contains("Virtual Crew"));

    const Response status = send(nam, QUrl(base + "/api/status"), false);
    EXPECT_EQ(status.status, 200);
    EXPECT_EQ(status.cors, QByteArray("*"));
    const QJsonObject json = QJsonDocument::fromJson(status.body).object();
    EXPECT_EQ(json["nextAction"].toString(), "TAXI checklist");

    EXPECT_EQ(send(nam, QUrl(base + "/api/primary"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/secondary"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/start-flight"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/accelerate"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/reset"), true).status, 200);
    EXPECT_EQ(crew.primary, 1);
    EXPECT_EQ(crew.secondary, 1);
    EXPECT_EQ(crew.start, 1);
    EXPECT_EQ(crew.accelerate, 1);
    EXPECT_EQ(crew.reset, 1);
}
