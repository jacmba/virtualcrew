// The GraphQL bodies and answers of the Fenix gateway adapter (no network: the static helpers).

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include "application/ports/VirtualPurserPort.h"
#include "infrastructure/fenix/FenixGateway.h"

using vc::infra::FenixGateway;

namespace {

QJsonObject object(const QByteArray& body) {
    return QJsonDocument::fromJson(body).object();
}

}  // namespace

TEST(FenixGateway, TheDefaultEndpointIsTheLocalGateway) {
    EXPECT_EQ(FenixGateway::defaultEndpoint(), "http://127.0.0.1:8083/graphql");
}

TEST(FenixGateway, ReadAsksForTheDataRefsAndTheirAvailability) {
    const auto body = FenixGateway::readBody({FenixGateway::CABIN_READY, FenixGateway::CABIN_READY_AVAILABLE});
    const auto query = object(body).value("query").toString();
    EXPECT_TRUE(query.contains("dataRef"));
    EXPECT_TRUE(query.contains("aircraft.communication.cids.cabinReady"));
    EXPECT_TRUE(query.contains("aircraft.communication.cids.cabinReady.available"));
}

TEST(FenixGateway, WriteBoolCarriesTheNameAndTheValue) {
    const auto request = object(FenixGateway::writeBoolBody(FenixGateway::CABIN_READY, true));
    EXPECT_TRUE(request.value("query").toString().contains("writeBool"));
    const auto variables = request.value("variables").toObject();
    EXPECT_EQ(variables.value("name").toString(), "aircraft.communication.cids.cabinReady");
    EXPECT_TRUE(variables.value("value").toBool());
}

TEST(FenixGateway, TheVirtualPurserSettingsAreTheFourKeysWithoutTheCabinLights) {
    const auto keys = FenixGateway::virtualPurserSettings();
    EXPECT_EQ(keys.size(), 4);
    EXPECT_FALSE(keys.contains("virtual_purser_cabin_lights_control_enabled"));
    for (const auto* key : {"virtual_purser_announcements_enabled", "virtual_purser_doors_arming_enabled",
                            "virtual_purser_fap_control_enabled",
                            "cabin_ready_call_enabled"}) {
        EXPECT_TRUE(keys.contains(key)) << key;
    }
}

TEST(FenixGateway, TheSettingMutationIsTheOneOfTheEfbWithTextValuesAndNoPersistence) {
    const auto request = object(FenixGateway::settingBody("cabin_ready_call_enabled", false));
    EXPECT_TRUE(request.value("query").toString().contains("setSetting(setSetting: $setSetting)"));
    EXPECT_TRUE(request.value("query").toString().contains("SetSettingInput!"));
    const auto input = request.value("variables").toObject().value("setSetting").toObject();
    EXPECT_EQ(input.value("key").toString(), "cabin_ready_call_enabled");
    ASSERT_TRUE(input.value("value").isString());
    EXPECT_EQ(input.value("value").toString(), "false");
    ASSERT_TRUE(input.value("persist").isBool());
    EXPECT_FALSE(input.value("persist").toBool());
    EXPECT_EQ(object(FenixGateway::settingBody("x", true)).value("variables").toObject().value("setSetting").toObject()
                  .value("value").toString(),
              "true");
}

TEST(FenixGateway, TheSettingsQueryListsTheRowsOfTheSettingsPage) {
    const auto query = object(FenixGateway::settingsBody()).value("query").toString();
    EXPECT_TRUE(query.contains("settings { softwareVersion state { settings { key category value"));
}

TEST(FenixGateway, ThePurserSettingsAreReadFromTheListAndTheOthersIgnored) {
    const auto found = FenixGateway::parsePurserSettings(R"({"data":{"settings":{"softwareVersion":"3.0","state":{"settings":[
        {"key":"weight_unit","value":"kg"},
        {"key":"virtual_purser_announcements_enabled","category":"cabin","value":"true","type":"boolean","writable":true},
        {"key":"virtual_purser_doors_arming_enabled","value":false},
        {"key":"virtual_purser_fap_control_enabled","value":"false"},
        {"key":"cabin_ready_call_enabled","value":"TRUE"},
        {"key":"virtual_purser_cabin_lights_control_enabled","value":null}]}}}})");
    ASSERT_TRUE(found.has_value());
    ASSERT_EQ(found->size(), 4u);  // the one with a null value is skipped
    EXPECT_EQ((*found)[0], (vc::app::PurserSetting{"virtual_purser_announcements_enabled", true}));
    EXPECT_EQ((*found)[1], (vc::app::PurserSetting{"virtual_purser_doors_arming_enabled", false}));
    EXPECT_EQ((*found)[2], (vc::app::PurserSetting{"virtual_purser_fap_control_enabled", false}));
    EXPECT_EQ((*found)[3], (vc::app::PurserSetting{"cabin_ready_call_enabled", true}));
}

TEST(FenixGateway, ASettingsAnswerThatIsMissingOrEmptyIsNotUnderstood) {
    EXPECT_FALSE(FenixGateway::parsePurserSettings("garbage").has_value());
    EXPECT_FALSE(FenixGateway::parsePurserSettings(R"({"errors":[{"message":"x"}],"data":null})").has_value());
    EXPECT_FALSE(FenixGateway::parsePurserSettings(R"({"data":{"settings":{"state":{"settings":[]}}}})").has_value());
    // a Fenix without those keys: understood, nothing to switch off
    const auto none = FenixGateway::parsePurserSettings(R"({"data":{"settings":{"state":{"settings":[{"key":"a","value":"1"}]}}}})");
    ASSERT_TRUE(none.has_value());
    EXPECT_TRUE(none->empty());
}

TEST(FenixGateway, ASettingWriteSucceedsOnlyWithSuccessTrueAndNoErrors) {
    EXPECT_TRUE(FenixGateway::parseSettingSucceeded(R"({"data":{"settings":{"setSetting":{"success":true}}}})"));
    EXPECT_FALSE(FenixGateway::parseSettingSucceeded(R"({"data":{"settings":{"setSetting":{"success":false}}}})"));
    EXPECT_FALSE(FenixGateway::parseSettingSucceeded(R"({"errors":[{"message":"x"}],"data":null})"));
    EXPECT_FALSE(FenixGateway::parseSettingSucceeded("garbage"));
}

TEST(FenixGateway, TheCabinStateIsParsedFromTheAnswer) {
    const auto state = FenixGateway::parseCabinState(
        R"({"data":{"dataRef":{"r0":{"value":true},"r1":{"value":false}}}})");
    ASSERT_TRUE(state.has_value());
    EXPECT_TRUE(state->ready);
    EXPECT_FALSE(state->available);
    EXPECT_FALSE(FenixGateway::parseCabinState("not json").has_value());
    EXPECT_FALSE(FenixGateway::parseCabinState(R"({"errors":[{"message":"x"}]})").has_value());
}

TEST(FenixGateway, AWriteSucceedsWhenTheAnswerHasDataAndNoErrors) {
    EXPECT_TRUE(FenixGateway::parseWriteSucceeded(R"({"data":{"dataRef":{"writeBool":true}}})"));
    EXPECT_FALSE(FenixGateway::parseWriteSucceeded(R"({"errors":[{"message":"x"}],"data":null})"));
    EXPECT_FALSE(FenixGateway::parseWriteSucceeded("garbage"));
}

// --- the adapter against a local server that plays the gateway ---------------------------------------------------------

namespace {

QCoreApplication& ensureApp() {
    static int argc = 1;
    static char name[] = "vc_qt_tests";
    static char* argv[] = {name, nullptr};
    if (QCoreApplication::instance() == nullptr) {
        static QCoreApplication instance(argc, argv);
        return instance;
    }
    return *QCoreApplication::instance();
}

/** A gateway on 127.0.0.1: answers the settings query with a list and every mutation with success; records the bodies */
class FakeGateway {
public:
    explicit FakeGateway(bool answers = true) : answers_(answers) {
        QObject::connect(&server_, &QTcpServer::newConnection, [this] {
            while (auto* socket = server_.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, [this, socket] { onData(socket); });
            }
        });
        server_.listen(QHostAddress::LocalHost, 0);
    }
    QString endpoint() const { return QString("http://127.0.0.1:%1/graphql").arg(server_.serverPort()); }
    QList<QJsonObject> bodies;

private:
    void onData(QTcpSocket* socket) {
        buffer_[socket] += socket->readAll();
        const auto& data = buffer_[socket];
        const int headerEnd = data.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            return;
        }
        const int at = data.toLower().indexOf("content-length:");
        const int length = at < 0 ? 0 : data.mid(at + 15, data.indexOf("\r\n", at) - at - 15).trimmed().toInt();
        if (data.size() < headerEnd + 4 + length) {
            return;
        }
        const auto request = QJsonDocument::fromJson(data.mid(headerEnd + 4, length)).object();
        buffer_.remove(socket);
        bodies.push_back(request);
        if (!answers_) {
            return;  // the Fenix that never answers
        }
        const QByteArray answer = request.value("query").toString().startsWith("query")
            ? R"({"data":{"settings":{"state":{"settings":[{"key":"virtual_purser_announcements_enabled","value":"true"},{"key":"cabin_ready_call_enabled","value":"false"}]}}}})"
            : R"({"data":{"settings":{"setSetting":{"success":true}}}})";
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                      QByteArray::number(answer.size()) + "\r\nConnection: close\r\n\r\n" + answer);
        socket->disconnectFromHost();
    }

    QTcpServer server_;
    QHash<QTcpSocket*, QByteArray> buffer_;
    bool answers_;
};

}  // namespace

TEST(FenixGateway, ThePurserIsReadAndWrittenThroughTheGatewayWithSessionOnlyTextValues) {
    ensureApp();
    FakeGateway server;
    FenixGateway gateway(server.endpoint());

    std::optional<std::vector<vc::app::PurserSetting>> read;
    bool readAnswered = false;
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    gateway.readVirtualPurser([&](std::optional<std::vector<vc::app::PurserSetting>> settings) {
        read = std::move(settings);
        readAnswered = true;
        loop.quit();
    });
    loop.exec();
    ASSERT_TRUE(readAnswered);
    ASSERT_TRUE(read.has_value());
    ASSERT_EQ(read->size(), 2u);
    EXPECT_TRUE((*read)[0].on);
    EXPECT_FALSE((*read)[1].on);

    bool written = false;
    bool writeAnswered = false;
    QEventLoop loop2;
    QTimer::singleShot(5000, &loop2, &QEventLoop::quit);
    gateway.writeVirtualPurser({{"virtual_purser_announcements_enabled", false}, {"virtual_purser_fap_control_enabled", false}},
                               [&](bool ok) {
                                   written = ok;
                                   writeAnswered = true;
                                   loop2.quit();
                               });
    loop2.exec();
    ASSERT_TRUE(writeAnswered);
    EXPECT_TRUE(written);
    ASSERT_EQ(server.bodies.size(), 3);  // the read and the two writes
    const auto input = server.bodies[1].value("variables").toObject().value("setSetting").toObject();
    EXPECT_EQ(input.value("value").toString(), "false");
    EXPECT_FALSE(input.value("persist").toBool(true));
}

TEST(FenixGateway, ABlockingWriteWaitsForTheAnswersAndGivesUpAtTheTimeout) {
    ensureApp();
    {
        FakeGateway server;
        FenixGateway gateway(server.endpoint());
        EXPECT_TRUE(gateway.writeVirtualPurserBlocking({{"virtual_purser_fap_control_enabled", true},
                                                        {"cabin_ready_call_enabled", true}},
                                                       1000));
        EXPECT_EQ(server.bodies.size(), 2);
    }
    {
        FakeGateway silent(false);
        FenixGateway gateway(silent.endpoint());
        QElapsedTimer timer;
        timer.start();
        EXPECT_FALSE(gateway.writeVirtualPurserBlocking({{"cabin_ready_call_enabled", true}}, 300));
        EXPECT_LT(timer.elapsed(), 2000);
    }
    {
        // nothing listens: refused at once
        FenixGateway gone("http://127.0.0.1:1/graphql");
        QElapsedTimer timer;
        timer.start();
        EXPECT_FALSE(gone.writeVirtualPurserBlocking({{"cabin_ready_call_enabled", true}}, 1000));
        EXPECT_LT(timer.elapsed(), 2000);
    }
}

TEST(FenixGateway, AGatewayThatIsGoneAnswersTheReadWithNothing) {
    ensureApp();
    FenixGateway gone("http://127.0.0.1:1/graphql");
    bool answered = false;
    bool understood = true;
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    gone.readVirtualPurser([&](std::optional<std::vector<vc::app::PurserSetting>> settings) {
        answered = true;
        understood = settings.has_value();
        loop.quit();
    });
    loop.exec();
    EXPECT_TRUE(answered);
    EXPECT_FALSE(understood);
}
