#include <gtest/gtest.h>

#include "infrastructure/simbrief/SimBriefParser.h"

using vc::infra::parseSimBriefOfp;

namespace {

/** What SimBrief sends (reduced), numbers as strings as SimBrief writes them */
QByteArray ofp(const char* units, const char* extraFuel = "") {
    return QByteArray(R"({
  "fetch": {"userid": "1", "status": "Success"},
  "general": {"icao_airline": "VLG", "flight_number": "8001"},
  "origin": {"icao_code": "LEBL"},
  "destination": {"icao_code": "LEMD"},
  "aircraft": {"icaocode": "B38M", "reg": "EC-MXY"},
  "fuel": {"est_burn": "5000", "plan_ramp": "8000", "plan_takeoff": "7800")") +
           extraFuel + R"(},
  "weights": {"est_zfw": "60000", "est_tow": "67800", "est_ldw": "62800",
              "max_zfw": "65952", "max_tow": "82191", "max_ldw": "69308", "pax_count": "150",
              "oew": "41800", "pax_weight": "84", "cargo": "1900", "payload": "14500"},
  "params": {"time_generated": "1800000000", "units": ")" + QByteArray(units) + R"("}
})";
}

}  // namespace

TEST(SimBriefParser, ReadsAPlanInKilograms) {
    const auto result = parseSimBriefOfp(ofp("kgs"));
    ASSERT_TRUE(result.plan.has_value()) << result.error;
    const auto& p = *result.plan;
    EXPECT_EQ(p.airlineIcao, "VLG");
    EXPECT_EQ(p.flightNumber, "8001");
    EXPECT_EQ(p.origin, "LEBL");
    EXPECT_EQ(p.destination, "LEMD");
    EXPECT_EQ(p.aircraftIcao, "B38M");
    EXPECT_EQ(p.registration, "EC-MXY");
    EXPECT_DOUBLE_EQ(*p.tripFuelKg, 5000.0);
    EXPECT_DOUBLE_EQ(*p.plannedRampFuelKg, 8000.0);
    EXPECT_DOUBLE_EQ(*p.plannedTakeoffFuelKg, 7800.0);
    EXPECT_DOUBLE_EQ(*p.estZfwKg, 60000.0);
    EXPECT_DOUBLE_EQ(*p.estTowKg, 67800.0);
    EXPECT_DOUBLE_EQ(*p.estLdwKg, 62800.0);
    EXPECT_DOUBLE_EQ(*p.maxZfwKg, 65952.0);
    EXPECT_DOUBLE_EQ(*p.maxTowKg, 82191.0);
    EXPECT_DOUBLE_EQ(*p.maxLdwKg, 69308.0);
    EXPECT_EQ(p.paxCount, 150);
    EXPECT_DOUBLE_EQ(*p.oewKg, 41800.0);
    EXPECT_DOUBLE_EQ(*p.paxUnitWeightKg, 84.0);
    EXPECT_DOUBLE_EQ(*p.cargoKg, 1900.0);
    EXPECT_DOUBLE_EQ(*p.payloadKg, 14500.0);
    EXPECT_EQ(p.generatedUnix, 1800000000LL);
}

TEST(SimBriefParser, ConvertsPoundsToKilograms) {
    const auto result = parseSimBriefOfp(ofp("lbs"));
    ASSERT_TRUE(result.plan.has_value());
    EXPECT_NEAR(*result.plan->tripFuelKg, 5000.0 * 0.45359237, 1e-6);
    EXPECT_NEAR(*result.plan->maxLdwKg, 69308.0 * 0.45359237, 1e-6);
    EXPECT_EQ(result.plan->paxCount, 150);  // a count is not a weight
    EXPECT_NEAR(*result.plan->oewKg, 41800.0 * 0.45359237, 1e-6);
}

TEST(SimBriefParser, TripFuelFallsBackToTheEnrouteBurnOrTheFuelDifference) {
    auto json = ofp("kgs").replace("\"est_burn\": \"5000\"", "\"enroute_burn\": \"4900\"");
    auto result = parseSimBriefOfp(json);
    ASSERT_TRUE(result.plan.has_value());
    EXPECT_DOUBLE_EQ(*result.plan->tripFuelKg, 4900.0);

    json = ofp("kgs", R"(, "plan_landing": "2300")").replace("\"est_burn\": \"5000\"", "\"x\": \"0\"");
    result = parseSimBriefOfp(json);
    ASSERT_TRUE(result.plan.has_value());
    EXPECT_DOUBLE_EQ(*result.plan->tripFuelKg, 7800.0 - 2300.0);
}

TEST(SimBriefParser, AcceptsNumbersAndLeavesGarbageEmpty) {
    auto json = ofp("kgs").replace("\"max_ldw\": \"69308\"", "\"max_ldw\": \"n/a\"").replace("\"est_zfw\": \"60000\"", "\"est_zfw\": 60000");
    const auto result = parseSimBriefOfp(json);
    ASSERT_TRUE(result.plan.has_value());
    EXPECT_FALSE(result.plan->maxLdwKg);
    EXPECT_DOUBLE_EQ(*result.plan->estZfwKg, 60000.0);
}

TEST(SimBriefParser, AnErrorAnswerGivesNoPlan) {
    const auto result = parseSimBriefOfp(
        R"({"fetch":{"userid":"","static_id":"","status":"Error: Unknown UserID","time":"0.0002"}})");
    EXPECT_FALSE(result.plan.has_value());
    EXPECT_NE(result.error.find("Unknown UserID"), std::string::npos);
}

TEST(SimBriefParser, GarbageGivesNoPlan) {
    EXPECT_FALSE(parseSimBriefOfp("<html>oops</html>").plan.has_value());
    EXPECT_FALSE(parseSimBriefOfp("").plan.has_value());
    EXPECT_FALSE(parseSimBriefOfp("{}").plan.has_value());
    EXPECT_FALSE(parseSimBriefOfp("[1,2]").plan.has_value());
}
