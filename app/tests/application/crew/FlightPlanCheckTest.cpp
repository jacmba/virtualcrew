// Which flight plan may be used: not stale, same aircraft.

#include <gtest/gtest.h>

#include "application/crew/FlightPlanCheck.h"

using namespace vc;
using app::crew::flightPlanUsable;

namespace {

constexpr long long NOW = 1800000000;

domain::FlightPlan plan(long long ageS, const char* icao = "B38M") {
    domain::FlightPlan p;
    p.aircraftIcao = icao;
    p.generatedUnix = NOW - ageS;
    return p;
}

}  // namespace

TEST(FlightPlanCheck, AFreshPlanOfTheSameAircraftIsUsable) {
    std::string reason;
    EXPECT_TRUE(flightPlanUsable(plan(3600), NOW, "B38M", reason));
    EXPECT_TRUE(flightPlanUsable(plan(3600, "B737"), NOW, "B38M", reason));  // same family
    EXPECT_TRUE(flightPlanUsable(plan(23 * 3600), NOW, "B38M", reason));
}

TEST(FlightPlanCheck, APlanOlderThanADayIsRejectedWithTheReason) {
    std::string reason;
    EXPECT_FALSE(flightPlanUsable(plan(25 * 3600), NOW, "B38M", reason));
    EXPECT_NE(reason.find("25 hours"), std::string::npos);
}

TEST(FlightPlanCheck, APlanWithoutTimeIsRejected) {
    std::string reason;
    domain::FlightPlan p = plan(0);
    p.generatedUnix.reset();
    EXPECT_FALSE(flightPlanUsable(p, NOW, "B38M", reason));
    EXPECT_FALSE(reason.empty());
}

TEST(FlightPlanCheck, AnotherAircraftTypeIsRejected) {
    std::string reason;
    EXPECT_FALSE(flightPlanUsable(plan(60, "A20N"), NOW, "B38M", reason));
    EXPECT_NE(reason.find("A20N"), std::string::npos);
    EXPECT_FALSE(flightPlanUsable(plan(60, "B77W"), NOW, "B38M", reason));
}

TEST(FlightPlanCheck, UnknownTypesAreNotCompared) {
    std::string reason;
    EXPECT_TRUE(flightPlanUsable(plan(60, "A20N"), NOW, "", reason));
    EXPECT_TRUE(flightPlanUsable(plan(60, ""), NOW, "B38M", reason));
}

TEST(FlightPlanCheck, TheAirbusAndBoeingFamilies) {
    EXPECT_TRUE(app::crew::sameAircraftFamily("A20N", "A320"));
    EXPECT_TRUE(app::crew::sameAircraftFamily("A21N", "A319"));
    EXPECT_TRUE(app::crew::sameAircraftFamily("B738", "B38M"));
    EXPECT_FALSE(app::crew::sameAircraftFamily("A20N", "B38M"));
    EXPECT_TRUE(app::crew::sameAircraftFamily("B772", "B77W"));
}

TEST(FlightPlanCheck, TheTypeOfTheAtcModelOfTheSimulator) {
    EXPECT_EQ(app::crew::aircraftIcaoOf("B38M"), "B38M");
    EXPECT_EQ(app::crew::aircraftIcaoOf("TT:ATCCOM.AC_MODEL_B38M.0.text"), "B38M");
    EXPECT_EQ(app::crew::aircraftIcaoOf("TT:ATCCOM.AC_MODEL_A20N.0.text"), "A20N");
    EXPECT_EQ(app::crew::aircraftIcaoOf("Boeing 737 MAX"), "");
    EXPECT_EQ(app::crew::aircraftIcaoOf(""), "");
}
