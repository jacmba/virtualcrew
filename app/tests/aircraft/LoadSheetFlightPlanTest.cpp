// The load sheet completed with the SimBrief flight plan: trip fuel, landing weight, registration...

#include <gtest/gtest.h>

#include "aircraft/b38m/B38mLoadSheet.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/crew/LoadSheetBuilder.h"
#include "domain/VariableReader.h"

using namespace vc;
namespace var = b38m::var;

namespace {

/** 70 t takeoff weight with 9 t of fuel: zero fuel weight 61 t (margin 4952 kg to the 65952 kg maximum) */
domain::VariableSnapshot aircraft() {
    domain::VariableSnapshot sim;
    sim.set(var::TotalWeight, 70000.0);
    sim.set(var::EmptyWeight, 45000.0);
    sim.set(var::FuelQuantity, 9000.0);
    sim.set(var::MaxGrossWeight, 82000.0);
    sim.setText(var::AtcId, "EC-SIM");
    sim.setText(var::AtcAirline, "Vueling");
    sim.setText(var::AtcFlightNumber, "1234");
    return sim;
}

domain::FlightPlan plan() {
    domain::FlightPlan p;
    p.registration = "EC-OFP";
    p.airlineIcao = "VLG";
    p.flightNumber = "8001";
    p.aircraftIcao = "B38M";
    p.tripFuelKg = 5000.0;
    p.maxLdwKg = 66000.0;
    return p;
}

}  // namespace

TEST(LoadSheetFlightPlan, WithoutPlanTripFuelAndLandingWeightStayEmpty) {
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), nullptr);
    EXPECT_FALSE(sheet.tripFuel);
    EXPECT_FALSE(sheet.law);
    EXPECT_EQ(sheet.registration, "EC-SIM");
    EXPECT_EQ(sheet.airline, "Vueling");
    EXPECT_EQ(sheet.flightNumber, "1234");
    EXPECT_EQ(sheet.limitingWeight, "ZFW");
}

TEST(LoadSheetFlightPlan, TripFuelAndLandingWeightAreTakenFromThePlan) {
    const auto p = plan();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    ASSERT_TRUE(sheet.tripFuel);
    EXPECT_DOUBLE_EQ(*sheet.tripFuel, 5000.0);
    ASSERT_TRUE(sheet.law);
    EXPECT_DOUBLE_EQ(*sheet.law, 65000.0);  // the takeoff weight of the simulator - the trip fuel
    EXPECT_DOUBLE_EQ(*sheet.maxLaw, b38m::limits::MaxLandingWeight);  // the aircraft's own limit wins
    // LAW margin 69308 - 65000 = 4308 is smaller than the ZFW margin 4952
    EXPECT_DOUBLE_EQ(*sheet.underload, 4308.0);
    EXPECT_EQ(sheet.limitingWeight, "LAW");
}

TEST(LoadSheetFlightPlan, ALargeLandingMarginDoesNotChangeTheLimitingWeight) {
    auto p = plan();
    p.tripFuelKg = 12000.0;
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    EXPECT_DOUBLE_EQ(*sheet.law, 58000.0);
    EXPECT_DOUBLE_EQ(*sheet.underload, 4952.0);
    EXPECT_EQ(sheet.limitingWeight, "ZFW");
}

TEST(LoadSheetFlightPlan, TheMaximumLandingWeightOfThePlanIsUsedWhenTheProfileHasNone) {
    auto profile = b38m::loadSheetProfile();
    profile.maxLandingWeight = 0.0;
    const auto p = plan();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), profile, &p);
    EXPECT_DOUBLE_EQ(*sheet.maxLaw, 66000.0);
    EXPECT_DOUBLE_EQ(*sheet.underload, 1000.0);  // 66000 - 65000
    EXPECT_EQ(sheet.limitingWeight, "LAW");
    // no maximum at all: the landing weight is shown but it limits nothing
    auto none = plan();
    none.maxLdwKg.reset();
    const auto unlimited = app::crew::buildLoadSheet(aircraft(), profile, &none);
    EXPECT_TRUE(unlimited.law);
    EXPECT_EQ(unlimited.limitingWeight, "ZFW");
}

TEST(LoadSheetFlightPlan, RegistrationAirlineAndFlightNumberComeFromThePlanFirst) {
    const auto p = plan();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    EXPECT_EQ(sheet.registration, "EC-OFP");
    EXPECT_EQ(sheet.airline, "VLG");
    EXPECT_EQ(sheet.flightNumber, "8001");
}

TEST(LoadSheetFlightPlan, TheSimulatorValuesRemainWhereThePlanHasNone) {
    auto p = plan();
    p.registration = "  ";
    p.airlineIcao.clear();
    p.flightNumber.clear();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    EXPECT_EQ(sheet.registration, "EC-SIM");
    EXPECT_EQ(sheet.airline, "Vueling");
    EXPECT_EQ(sheet.flightNumber, "1234");
}

TEST(LoadSheetFlightPlan, ThePlanFillsWhatTheSimulatorDoesNotGive) {
    domain::VariableSnapshot sim = aircraft();
    sim.setText(var::AtcId, "");
    sim.setText(var::AtcAirline, "");
    sim.setText(var::AtcFlightNumber, "");
    const auto p = plan();
    const auto sheet = app::crew::buildLoadSheet(sim, b38m::loadSheetProfile(), &p);
    EXPECT_EQ(sheet.registration, "EC-OFP");
    EXPECT_EQ(sheet.airline, "VLG");
    EXPECT_EQ(sheet.flightNumber, "8001");
}

TEST(LoadSheetFlightPlan, APlanWithoutTripFuelLeavesTheLandingWeightEmpty) {
    auto p = plan();
    p.tripFuelKg.reset();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    EXPECT_FALSE(sheet.tripFuel);
    EXPECT_FALSE(sheet.law);
    // without the takeoff weight of the simulator there is no landing weight either
    domain::VariableSnapshot nothing;
    const auto fresh = plan();
    const auto empty = app::crew::buildLoadSheet(nothing, b38m::loadSheetProfile(), &fresh);
    EXPECT_TRUE(empty.tripFuel);
    EXPECT_FALSE(empty.law);
}
