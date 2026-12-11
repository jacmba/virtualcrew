// The GraphQL bodies and answers of the Fenix gateway adapter (no network: the static helpers).

#include <gtest/gtest.h>

#include <QJsonDocument>
#include <QJsonObject>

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

TEST(FenixGateway, TheVirtualPurserSettingsAreTheFiveKeysAndAreNotPersisted) {
    const auto keys = FenixGateway::virtualPurserSettings();
    EXPECT_EQ(keys.size(), 5);
    for (const auto* key : {"virtual_purser_announcements_enabled", "virtual_purser_doors_arming_enabled",
                            "virtual_purser_cabin_lights_control_enabled", "virtual_purser_fap_control_enabled",
                            "cabin_ready_call_enabled"}) {
        EXPECT_TRUE(keys.contains(key)) << key;
    }
    const auto request = object(FenixGateway::settingBody("cabin_ready_call_enabled", false));
    EXPECT_TRUE(request.value("query").toString().contains("persist: false"));
    EXPECT_EQ(request.value("variables").toObject().value("key").toString(), "cabin_ready_call_enabled");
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
