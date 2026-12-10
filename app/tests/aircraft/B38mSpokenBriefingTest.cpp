#include <gtest/gtest.h>

#include "aircraft/b38m/briefing/B38mSpokenBriefing.h"

using namespace vc;
using domain::BriefingKind;
using domain::BriefingValues;

namespace {

BriefingValues takeoff(const std::string& transcript) {
    return b38m::parseSpokenBriefing(BriefingKind::Takeoff, transcript);
}

BriefingValues approach(const std::string& transcript) {
    return b38m::parseSpokenBriefing(BriefingKind::Approach, transcript);
}

}  // namespace

TEST(SpokenTakeoffBriefing, ARealisticBriefingGivesItsValuesAndIgnoresTheRest) {
    const auto values = takeoff(
        "this is the departure briefing for runway two seven left flaps five thrust to one assumed temperature "
        "the speeds are v one one four five rotate one four nine v two one five two initial altitude five thousand "
        "qnh one zero one three cruise flight level three five zero packs off start sequence engine two then one "
        "anti ice off in case of engine failure before v one we reject after v one we continue straight ahead "
        "the engine failure procedure is to climb to the acceleration altitude and then the threats are birds");
    EXPECT_EQ(values.at("runway"), "27L");
    EXPECT_EQ(values.at("flaps"), "5");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    EXPECT_EQ(values.at("initialAltitude"), "5000");
    EXPECT_EQ(values.at("qnh"), "1013");
    EXPECT_EQ(values.at("cruiseAltitude"), "FL350");
    EXPECT_EQ(values.at("packs"), "OFF");
    EXPECT_EQ(values.at("startSequence"), "2 then 1");
    EXPECT_EQ(values.at("antiIce"), "OFF");
    EXPECT_EQ(values.count("engineFailure"), 0u);
    EXPECT_EQ(values.count("threats"), 0u);
}

TEST(SpokenTakeoffBriefing, TheRunwayInSeveralWays) {
    EXPECT_EQ(takeoff("runway two seven left").at("runway"), "27L");
    EXPECT_EQ(takeoff("runway twenty seven right").at("runway"), "27R");
    EXPECT_EQ(takeoff("runway zero niner").at("runway"), "09");
    EXPECT_EQ(takeoff("runway nine").at("runway"), "09");
    EXPECT_EQ(takeoff("runway three six center").at("runway"), "36C");
    EXPECT_EQ(takeoff("runway in use is one eight").at("runway"), "18");
    EXPECT_EQ(takeoff("runway two seven zero").at("runway"), "27");
    EXPECT_EQ(takeoff("runway heading two seven zero").count("runway"), 0u);
    EXPECT_EQ(takeoff("runway four zero").count("runway"), 0u);
}

TEST(SpokenTakeoffBriefing, TheFlapsAreOneOfTheChoices) {
    EXPECT_EQ(takeoff("flaps one").at("flaps"), "1");
    EXPECT_EQ(takeoff("flaps fifteen").at("flaps"), "15");
    EXPECT_EQ(takeoff("flaps one five").at("flaps"), "15");
    EXPECT_EQ(takeoff("flaps ten").at("flaps"), "10");
    EXPECT_EQ(takeoff("flaps up on schedule").count("flaps"), 0u);
    EXPECT_EQ(takeoff("flaps thirty").count("flaps"), 0u);
    EXPECT_EQ(takeoff("flaps five v one one four five").at("flaps"), "5");
}

TEST(SpokenTakeoffBriefing, TheSpeedsInTheWaysPilotsSayThem) {
    auto values = takeoff("vee one one forty five vee r one forty nine vee two one fifty two");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    values = takeoff("v one is a hundred and forty five rotate at one hundred forty nine v two one hundred fifty two");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    values = takeoff("v one one four five v r one four nine v two one five two");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
}

TEST(SpokenTakeoffBriefing, TheSmallModelMishearsTheKeywordsOfTheSpeeds) {
    // what the model of the testbench (vosk-model-small-en-us) made of recorded "V one one four five ..."
    const auto values = takeoff("be one one four five br one four niner we two one five two");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    EXPECT_TRUE(takeoff("we two hundred people be one hundred percent sure").empty());
}

TEST(SpokenTakeoffBriefing, AKeywordWithoutAValueIsSkipped) {
    const auto values = takeoff("before v one we reject after v one we continue rotate and climb v two plus fifteen");
    EXPECT_EQ(values.count("v1"), 0u);
    EXPECT_EQ(values.count("vr"), 0u);
    EXPECT_EQ(values.count("v2"), 0u);
    EXPECT_TRUE(takeoff("").empty());
    EXPECT_TRUE(takeoff("good morning everybody lovely weather today").empty());
}

TEST(SpokenTakeoffBriefing, ALaterMentionOverridesTheEarlierOne) {
    const auto values = takeoff("v one one four five runway two seven left sorry v one one four six runway two six");
    EXPECT_EQ(values.at("v1"), "146");
    EXPECT_EQ(values.at("runway"), "26");
}

TEST(SpokenTakeoffBriefing, AltitudesInFeetOrFlightLevels) {
    EXPECT_EQ(takeoff("initial altitude five thousand").at("initialAltitude"), "5000");
    EXPECT_EQ(takeoff("initial climb altitude five thousand five hundred feet").at("initialAltitude"), "5500");
    EXPECT_EQ(takeoff("initial altitude flight level seven zero").at("initialAltitude"), "FL070");
    EXPECT_EQ(takeoff("we are cleared to flight level seventy").at("initialAltitude"), "FL070");
    EXPECT_EQ(takeoff("climb to fifteen hundred").at("initialAltitude"), "1500");
    EXPECT_EQ(takeoff("cruise altitude flight level three fifty").at("cruiseAltitude"), "FL350");
    EXPECT_EQ(takeoff("cruise level three five zero").at("cruiseAltitude"), "FL350");
    EXPECT_EQ(takeoff("cruising at thirty five thousand").at("cruiseAltitude"), "FL350");
}

TEST(SpokenTakeoffBriefing, TheQnhInHectopascals) {
    EXPECT_EQ(takeoff("qnh one zero one three").at("qnh"), "1013");
    EXPECT_EQ(takeoff("q n h ten thirteen").at("qnh"), "1013");
    EXPECT_EQ(takeoff("altimeter one thousand and thirteen").at("qnh"), "1013");
    EXPECT_EQ(takeoff("qnh niner niner eight").at("qnh"), "998");
    EXPECT_EQ(takeoff("qnh eight eight eight").count("qnh"), 0u);
    EXPECT_EQ(takeoff("altimeter two nine nine two").count("qnh"), 0u);  // inches of mercury: not for the form
}

TEST(SpokenTakeoffBriefing, PacksStartSequenceAndAntiIce) {
    EXPECT_EQ(takeoff("packs off for takeoff").at("packs"), "OFF");
    EXPECT_EQ(takeoff("packs on").at("packs"), "ON");
    EXPECT_EQ(takeoff("packs auto").at("packs"), "ON");
    EXPECT_EQ(takeoff("start sequence engine one then two").at("startSequence"), "1 then 2");
    EXPECT_EQ(takeoff("start two then one").at("startSequence"), "2 then 1");
    EXPECT_EQ(takeoff("after start anti ice").count("startSequence"), 0u);
    EXPECT_EQ(takeoff("anti ice engine and wing").at("antiIce"), "ENG+WING");
    EXPECT_EQ(takeoff("anti ice on engine only").at("antiIce"), "ENG");
    EXPECT_EQ(takeoff("anti ice off").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("no anti ice needed").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("landing elevation minus fifty").at("landingElevation"), "-50");
    EXPECT_EQ(takeoff("landing elevation one two zero").at("landingElevation"), "120");
}

TEST(SpokenTakeoffBriefing, TheApproachKeywordsDoNothingInATakeoffBriefing) {
    EXPECT_TRUE(takeoff("autobrake max minimums two hundred").empty());
}

TEST(SpokenApproachBriefing, ARealisticBriefing) {
    const auto values = approach(
        "we will fly the ils approach runway two seven left minimums two hundred and ten feet flaps thirty "
        "autobrake two vee ref one four two in case of go around we climb straight ahead to three thousand "
        "this is not the last flight the threats are birds and wind");
    EXPECT_EQ(values.at("approach"), "ILS");
    EXPECT_EQ(values.at("runway"), "27L");
    EXPECT_EQ(values.at("minimums"), "210");
    EXPECT_EQ(values.at("flaps"), "30");
    EXPECT_EQ(values.at("autobrake"), "2");
    EXPECT_EQ(values.at("vref"), "142");
    EXPECT_EQ(values.at("goAroundAltitude"), "3000");
    EXPECT_EQ(values.at("lastFlight"), "NO");
    EXPECT_EQ(values.count("threats"), 0u);
}

TEST(SpokenApproachBriefing, ApproachTypes) {
    EXPECT_EQ(approach("rnav approach").at("approach"), "RNAV");
    EXPECT_EQ(approach("rnp approach").at("approach"), "RNAV");
    EXPECT_EQ(approach("vor approach").at("approach"), "VOR");
    EXPECT_EQ(approach("localizer approach").at("approach"), "LOC");
    EXPECT_EQ(approach("ndb approach").at("approach"), "NDB");
    EXPECT_EQ(approach("visual approach").at("approach"), "VISUAL");
    EXPECT_EQ(approach("we have a visual on the runway").count("approach"), 0u);
}

TEST(SpokenApproachBriefing, MinimumsFlapsAutobrakeAndSpeeds) {
    EXPECT_EQ(approach("minimum two hundred").at("minimums"), "200");
    EXPECT_EQ(approach("decision altitude two zero zero").at("minimums"), "200");
    EXPECT_EQ(approach("da is one hundred and ninety feet").at("minimums"), "190");
    EXPECT_EQ(approach("flaps forty").at("flaps"), "40");
    EXPECT_EQ(approach("flaps three zero").at("flaps"), "30");
    EXPECT_EQ(approach("flaps fifteen for the go around").count("flaps"), 0u);
    EXPECT_EQ(approach("auto brake max").at("autobrake"), "MAX");
    EXPECT_EQ(approach("autobrake three").at("autobrake"), "3");
    EXPECT_EQ(approach("autobrake one").at("autobrake"), "1");
    EXPECT_EQ(approach("v ref one three eight").at("vref"), "138");
    EXPECT_EQ(approach("vref one thirty eight").at("vref"), "138");
}

TEST(SpokenApproachBriefing, TheGoAroundAltitudeAndTheLastFlight) {
    EXPECT_EQ(approach("go around altitude three thousand").at("goAroundAltitude"), "3000");
    EXPECT_EQ(approach("missed approach altitude flight level one zero zero").at("goAroundAltitude"), "FL100");
    EXPECT_EQ(approach("go around flaps fifteen toga").count("goAroundAltitude"), 0u);
    EXPECT_EQ(approach("last flight of the day yes").at("lastFlight"), "YES");
    EXPECT_EQ(approach("it is the last flight").at("lastFlight"), "YES");
    EXPECT_EQ(approach("last flight no").at("lastFlight"), "NO");
}
