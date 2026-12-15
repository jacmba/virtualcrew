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
#include <optional>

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
    void performBriefing(domain::BriefingKind kind, domain::BriefingValues values) override {
        briefedKind = kind;
        briefed = std::move(values);
    }
    void setBriefingDraft(domain::BriefingKind kind, domain::BriefingValues typed) override {
        draftKind = kind;
        draft = std::move(typed);
        ++drafts;
    }
    void togglePreflightAcceleration() override { ++accelerate; }
    void previousPhase() override { ++previous; }
    void nextPhase() override { ++next; }
    void resetFlight() override { ++reset; }
    void updateSettings(app::Settings) override {}
    void runTestAction(const std::string&) override {}
    void showWindow() override { ++show; }
    void signLoadSheet(std::string name) override { signedBy = std::move(name); }
    void openLoadSheet() override { ++openSheet; }
    const std::optional<app::LoadSheetRecord>& loadSheet() const override { return record; }
    void setInputFocus(bool focused, bool numeric) override { inputFocus = {focused, numeric}; }

    const app::CrewStatusView& status() const override { return view; }
    const app::Settings& settings() const override { return settingsValue; }
    const app::AircraftRegistry& aircraftModules() const override { return registry; }
    std::vector<app::TestAction> testActions() const override { return {}; }
    std::vector<app::BriefingField> briefingFields(domain::BriefingKind kind) const override {
        using Type = app::BriefingField::Type;
        if (kind == domain::BriefingKind::Takeoff) {
            std::vector<app::BriefingField> fields = {{"runway", "Runway", "27L"},
                                                      {"flaps", "Flaps", "5", Type::Choice, {"1", "5", "10"}},
                                                      {"elevation", "Elevation", "", Type::Number, {}, true}};
            // like the session: what was typed is the value of the form, marked as typed
            if (draftKind == kind) {
                for (auto& field : fields) {
                    if (const auto found = draft.find(field.key); found != draft.end()) {
                        field.defaultValue = found->second;
                        field.typed = true;
                    }
                }
            }
            return fields;
        }
        return {};
    }
    void addObserver(app::StatusObserver*) override {}
    void removeObserver(app::StatusObserver*) override {}

    app::CrewStatusView view = sampleStatus();
    app::Settings settingsValue;
    app::AircraftRegistry registry;
    int primary = 0, secondary = 0, start = 0, reset = 0, accelerate = 0, previous = 0, next = 0, show = 0;
    std::pair<bool, bool> inputFocus{false, false};
    std::optional<app::LoadSheetRecord> record;
    std::string signedBy;
    int openSheet = 0;
    std::optional<domain::BriefingKind> briefedKind;
    domain::BriefingValues briefed;
    std::optional<domain::BriefingKind> draftKind;
    domain::BriefingValues draft;
    int drafts = 0;
};

struct Response {
    int status = 0;
    QByteArray contentType;
    QByteArray body;
    QByteArray cors;
};

Response send(QNetworkAccessManager& nam, const QUrl& url, bool post, const QByteArray& body = {}) {
    nam.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest request(url);
    if (!body.isEmpty()) request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply* reply = post ? nam.post(request, body) : nam.get(request);
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    Response r;
    r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    r.contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
    r.body = reply->readAll();
    r.cors = reply->rawHeader("Access-Control-Allow-Origin");
    if (reply->error() != QNetworkReply::NoError && r.status < 400) ADD_FAILURE() << reply->errorString().toStdString();
    reply->deleteLater();
    return r;
}

}  // namespace

TEST(WebStatusJson, VoiceRecognitionIsInTheStatusForTheMicrophoneIcon) {
    app::CrewStatusView view = sampleStatus();
    EXPECT_FALSE(infra::statusToJson(view)["voice"].toObject()["enabled"].toBool());  // button mode: no icon

    view.voice.enabled = true;
    view.voice.available = true;
    view.voice.hardMuted = false;
    view.voice.say = {"gear up"};
    QJsonObject voice = infra::statusToJson(view)["voice"].toObject();
    EXPECT_TRUE(voice["listening"].toBool());
    EXPECT_FALSE(voice["muted"].toBool());
    EXPECT_EQ(voice["say"].toArray().at(0).toString(), "gear up");

    view.voice.softMuted = true;  // the push-to-talk is held
    voice = infra::statusToJson(view)["voice"].toObject();
    EXPECT_TRUE(voice["muted"].toBool());
    EXPECT_FALSE(voice["listening"].toBool());

    EXPECT_EQ(voice["micProblem"].toString(), "");
    view.voice.microphoneProblem = app::MicrophoneProblem::Silent;
    voice = infra::statusToJson(view)["voice"].toObject();
    EXPECT_EQ(voice["micProblem"].toString().toStdString(), app::microphoneProblemText(app::MicrophoneProblem::Silent));
    EXPECT_TRUE(voice["micProblem"].toString().contains("antivirus"));
    view.voice.microphoneProblem = app::MicrophoneProblem::NoAudio;
    voice = infra::statusToJson(view)["voice"].toObject();
    EXPECT_TRUE(voice["micProblem"].toString().contains("No audio"));
    view.voice.microphoneProblem = app::MicrophoneProblem::None;

    view.voice.available = false;
    view.voice.unavailableReason = "no model";
    voice = infra::statusToJson(view)["voice"].toObject();
    EXPECT_FALSE(voice["available"].toBool());
    EXPECT_EQ(voice["reason"].toString(), "no model");
}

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

TEST(WebStatusJson, TellsTheBriefingOfferedNow) {
    app::CrewStatusView s;
    EXPECT_EQ(infra::statusToJson(s)["briefings"].toObject()["available"].toString(), "");
    s.approachBriefingAvailable = true;
    EXPECT_EQ(infra::statusToJson(s)["briefings"].toObject()["available"].toString(), "approach");
    s.takeoffBriefingAvailable = true;
    EXPECT_EQ(infra::statusToJson(s)["briefings"].toObject()["available"].toString(), "takeoff");
}

TEST(WebStatusJson, ReadsTheValuesOfTheBriefingForm) {
    QJsonObject json;
    json["runway"] = " 27L ";
    json["flaps"] = "5";
    json["ignored"] = 3;
    const auto values = infra::briefingValuesFromJson(json);
    ASSERT_EQ(values.size(), 2u);
    EXPECT_EQ(values.at("runway"), "27L");
    EXPECT_EQ(values.at("flaps"), "5");
    EXPECT_EQ(infra::briefingKindFromName("approach"), domain::BriefingKind::Approach);
    EXPECT_FALSE(infra::briefingKindFromName("cruise").has_value());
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
    EXPECT_EQ(send(nam, QUrl(base + "/api/phase/previous"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/phase/next"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/phase/next"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/reset"), true).status, 200);
    EXPECT_EQ(send(nam, QUrl(base + "/api/show-window"), true).status, 200);
    EXPECT_EQ(crew.show, 1);
    EXPECT_EQ(crew.primary, 1);
    EXPECT_EQ(crew.secondary, 1);
    EXPECT_EQ(crew.start, 1);
    EXPECT_EQ(crew.accelerate, 1);
    EXPECT_EQ(crew.previous, 1);
    EXPECT_EQ(crew.next, 2);
    EXPECT_EQ(crew.reset, 1);
}

TEST(WebPanelServer, ServesTheFavicon) {
    ensureApp();
    FakeCrew crew;
    infra::WebPanelServer server(crew, crew);
    ASSERT_TRUE(server.listen(0));
    const QString base = QString("http://127.0.0.1:%1").arg(server.port());

    QNetworkAccessManager nam;
    const Response icon = send(nam, QUrl(base + "/favicon.png"), false);
    EXPECT_EQ(icon.status, 200);
    EXPECT_EQ(icon.contentType, QByteArray("image/png"));
    EXPECT_EQ(icon.body.mid(1, 3), QByteArray("PNG"));

    const Response page = send(nam, QUrl(base + "/"), false);
    EXPECT_TRUE(page.body.contains("rel=\"icon\" href=\"/favicon.png\""));
}

TEST(WebPanelServer, ServesAndPerformsTheBriefing) {
    ensureApp();
    FakeCrew crew;
    infra::WebPanelServer server(crew, crew);
    ASSERT_TRUE(server.listen(0));
    const QString base = QString("http://127.0.0.1:%1").arg(server.port());
    QNetworkAccessManager nam;

    const Response form = send(nam, QUrl(base + "/api/briefing/takeoff"), false);
    EXPECT_EQ(form.status, 200);
    const QJsonObject json = QJsonDocument::fromJson(form.body).object();
    EXPECT_EQ(json["kind"].toString(), "takeoff");
    EXPECT_EQ(json["title"].toString(), "Takeoff briefing");
    const QJsonArray fields = json["fields"].toArray();
    ASSERT_EQ(fields.size(), 3);
    EXPECT_EQ(fields[0].toObject()["key"].toString(), "runway");
    EXPECT_EQ(fields[0].toObject()["value"].toString(), "27L");
    EXPECT_EQ(fields[0].toObject()["type"].toString(), "text");
    EXPECT_EQ(fields[1].toObject()["type"].toString(), "choice");
    const QJsonArray choices = fields[1].toObject()["choices"].toArray();
    ASSERT_EQ(choices.size(), 3);
    EXPECT_EQ(choices[2].toString(), "10");
    EXPECT_EQ(fields[2].toObject()["type"].toString(), "number");
    EXPECT_TRUE(fields[2].toObject()["negative"].toBool());

    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/takeoff"), true, R"({"runway":"09","flaps":"1"})").status, 200);
    ASSERT_EQ(crew.briefedKind, domain::BriefingKind::Takeoff);
    EXPECT_EQ(crew.briefed.at("runway"), "09");
    EXPECT_EQ(crew.briefed.at("flaps"), "1");

    // the draft of what the captain typed (a dictated briefing does not overwrite it)
    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/takeoff/draft"), true, R"({"runway":"09"})").status, 200);
    EXPECT_EQ(crew.draftKind, domain::BriefingKind::Takeoff);
    EXPECT_EQ(crew.draft.at("runway"), "09");
    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/takeoff/draft"), true, "{}").status, 200);
    EXPECT_TRUE(crew.draft.empty());
    EXPECT_EQ(crew.drafts, 2);
    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/cruise/draft"), true, "{}").status, 404);
    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/takeoff/draft"), true, "not json").status, 400);

    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/cruise"), false).status, 404);
    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/approach"), true, "not json").status, 400);
}

TEST(WebPanelServer, ReportsTheFocusOfTheBriefingInputs) {
    ensureApp();
    FakeCrew crew;
    infra::WebPanelServer server(crew, crew);
    ASSERT_TRUE(server.listen(0));
    const QString base = QString("http://127.0.0.1:%1").arg(server.port());
    QNetworkAccessManager nam;

    EXPECT_EQ(send(nam, QUrl(base + "/api/input-focus"), true, R"({"focused":true,"numeric":true})").status, 200);
    EXPECT_EQ(crew.inputFocus, std::make_pair(true, true));
    EXPECT_EQ(send(nam, QUrl(base + "/api/input-focus"), true, R"({"focused":false,"numeric":false})").status, 200);
    EXPECT_EQ(crew.inputFocus, std::make_pair(false, false));
    EXPECT_EQ(send(nam, QUrl(base + "/api/input-focus"), true, "nonsense").status, 400);
}

TEST(WebPanelServer, ServesAndSignsTheLoadSheet) {
    ensureApp();
    FakeCrew crew;
    infra::WebPanelServer server(crew, crew);
    ASSERT_TRUE(server.listen(0));
    const QString base = QString("http://127.0.0.1:%1").arg(server.port());
    QNetworkAccessManager nam;

    // before the dispatcher came
    const QJsonObject none = QJsonDocument::fromJson(send(nam, QUrl(base + "/api/loadsheet"), false).body).object();
    EXPECT_FALSE(none["available"].toBool());
    EXPECT_FALSE(none.contains("sheet"));

    app::LoadSheetRecord record;
    record.sheet.aircraftType = "B737-8";
    record.sheet.registration = "EC-XYZ";
    record.sheet.zfw = 61234.0;
    record.sheet.pax = 150;
    record.sheet.paxZones.push_back({"CABIN", 12600.0, 150});
    crew.record = record;
    const Response response = send(nam, QUrl(base + "/api/loadsheet"), false);
    EXPECT_EQ(response.status, 200);
    EXPECT_EQ(response.cors, QByteArray("*"));
    const QJsonObject json = QJsonDocument::fromJson(response.body).object();
    EXPECT_TRUE(json["available"].toBool());
    EXPECT_FALSE(json["signed"].toBool());
    const QJsonObject sheet = json["sheet"].toObject();
    EXPECT_EQ(sheet["registration"].toString(), "EC-XYZ");
    EXPECT_EQ(sheet["zfw"].toDouble(), 61234.0);
    EXPECT_EQ(sheet["pax"].toInt(), 150);
    // a value the simulator did not give is null, never a guess
    EXPECT_TRUE(sheet["dow"].isNull());
    EXPECT_TRUE(sheet["macZfw"].isNull());
    EXPECT_TRUE(sheet["airline"].isNull());
    EXPECT_EQ(sheet["paxZones"].toArray().size(), 1);

    EXPECT_EQ(send(nam, QUrl(base + "/api/loadsheet/sign"), true, R"({"name":"Jane Doe"})").status, 200);
    EXPECT_EQ(crew.signedBy, "Jane Doe");
    EXPECT_EQ(send(nam, QUrl(base + "/api/loadsheet/sign"), true, "nonsense").status, 400);
    EXPECT_EQ(send(nam, QUrl(base + "/api/loadsheet/open"), true).status, 200);
    EXPECT_EQ(crew.openSheet, 1);

    // Coherent GT preflight for the Sign POST (Content-Type: application/json)
    nam.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest preflight(QUrl(base + "/api/loadsheet/sign"));
    preflight.setRawHeader("Access-Control-Request-Method", "POST");
    preflight.setRawHeader("Access-Control-Request-Headers", "content-type");
    QNetworkReply* options = nam.sendCustomRequest(preflight, "OPTIONS");
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    QObject::connect(options, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    EXPECT_EQ(options->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 204);
    EXPECT_EQ(options->rawHeader("Access-Control-Allow-Origin"), QByteArray("*"));
    EXPECT_TRUE(options->rawHeader("Access-Control-Allow-Methods").contains("POST"));
    EXPECT_TRUE(options->rawHeader("Access-Control-Allow-Headers").contains("Content-Type"));
    options->deleteLater();
}

TEST(WebStatusJson, TellsWhetherTheLoadSheetIsSigned) {
    app::CrewStatusView s = sampleStatus();
    s.loadSheetAvailable = true;
    s.loadSheetSigned = false;
    QJsonObject sheet = infra::statusToJson(s)["loadSheet"].toObject();
    EXPECT_TRUE(sheet["available"].toBool());
    EXPECT_FALSE(sheet["signed"].toBool());
    s.loadSheetSigned = true;
    EXPECT_TRUE(infra::statusToJson(s)["loadSheet"].toObject()["signed"].toBool());
}

TEST(WebPanelServer, TheBriefingFormShowsAgainWhatWasTypedWhenThePageIsOpenedLater) {
    ensureApp();
    FakeCrew crew;
    infra::WebPanelServer server(crew, crew);
    ASSERT_TRUE(server.listen(0));
    const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
    QNetworkAccessManager nam;

    const auto field = [&](const QString& key) {
        const Response form = send(nam, QUrl(base + "/api/briefing/takeoff"), false);
        for (const auto& item : QJsonDocument::fromJson(form.body).object()["fields"].toArray()) {
            if (item.toObject()["key"].toString() == key) {
                return item.toObject();
            }
        }
        return QJsonObject();
    };
    EXPECT_FALSE(field("runway")["typed"].toBool());
    EXPECT_EQ(field("runway")["value"].toString(), "27L");

    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/takeoff/draft"), true, R"({"runway":"09R","flaps":"10"})").status, 200);
    // the page is closed and opened again: a new request of the form
    EXPECT_EQ(field("runway")["value"].toString(), "09R");
    EXPECT_TRUE(field("runway")["typed"].toBool());
    EXPECT_EQ(field("flaps")["value"].toString(), "10");
    EXPECT_FALSE(field("elevation")["typed"].toBool());
    // and again: reading the form does not consume the draft
    EXPECT_EQ(field("runway")["value"].toString(), "09R");

    EXPECT_EQ(send(nam, QUrl(base + "/api/briefing/takeoff/draft"), true, "{}").status, 200);
    EXPECT_EQ(field("runway")["value"].toString(), "27L");
    EXPECT_FALSE(field("runway")["typed"].toBool());
}
