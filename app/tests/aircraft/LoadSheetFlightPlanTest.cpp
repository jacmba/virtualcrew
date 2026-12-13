// The load sheet completed with the SimBrief flight plan: trip fuel, landing weight, registration...

#include <gtest/gtest.h>

#include <string>
#include <vector>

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
    EXPECT_DOUBLE_EQ(*sheet.maxLaw, 66000.0);  // the plan's limit wins over the aircraft's published one
    // LAW margin 66000 - 65000 = 1000 is smaller than the ZFW margin 4952
    EXPECT_DOUBLE_EQ(*sheet.underload, 1000.0);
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

namespace {

/** A complete SimBrief OFP: the weights differ from the simulator's on purpose (70000 kg total, 61000 kg ZFW) */
domain::FlightPlan fullPlan() {
    auto p = plan();
    p.oewKg = 41800.0;
    p.paxCount = 160;
    p.paxUnitWeightKg = 85.0;
    p.cargoKg = 1900.0;
    p.payloadKg = 15500.0;
    p.estZfwKg = 57300.0;
    p.plannedTakeoffFuelKg = 8200.0;
    p.estTowKg = 65500.0;
    p.estLdwKg = 60600.0;
    p.tripFuelKg = 4900.0;
    p.maxZfwKg = 62731.0;
    p.maxTowKg = 79016.0;
    p.maxLdwKg = 66360.0;
    return p;
}

}  // namespace

TEST(LoadSheetFlightPlan, TheSimBriefValueWinsOverTheAircraftOne) {
    const auto p = fullPlan();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    EXPECT_DOUBLE_EQ(*sheet.dow, 41800.0);
    EXPECT_EQ(sheet.pax, 160);
    EXPECT_DOUBLE_EQ(*sheet.paxWeight, 160 * 85.0);
    EXPECT_DOUBLE_EQ(*sheet.cargo, 1900.0);
    EXPECT_DOUBLE_EQ(*sheet.trafficLoad, 15500.0);
    EXPECT_DOUBLE_EQ(*sheet.zfw, 57300.0);
    EXPECT_DOUBLE_EQ(*sheet.fuel, 8200.0);
    EXPECT_DOUBLE_EQ(*sheet.tow, 65500.0);
    EXPECT_DOUBLE_EQ(*sheet.tripFuel, 4900.0);
    EXPECT_DOUBLE_EQ(*sheet.law, 60600.0);  // the plan's landing weight, not TOW - trip
    EXPECT_DOUBLE_EQ(*sheet.maxZfw, 62731.0);
    EXPECT_DOUBLE_EQ(*sheet.maxTow, 79016.0);
    EXPECT_DOUBLE_EQ(*sheet.maxLaw, 66360.0);
    // the margins: ZFW 5431, TOW 13516, LAW 5760
    EXPECT_DOUBLE_EQ(*sheet.underload, 62731.0 - 57300.0);
    EXPECT_EQ(sheet.limitingWeight, "ZFW");
    EXPECT_EQ(sheet.fromPlan.size(), 11u);
}

TEST(LoadSheetFlightPlan, TheAircraftValuesAreTheFallbackWithoutThePlanOrForWhatItDoesNotGive) {
    // no plan: all the aircraft's
    const auto none = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), nullptr);
    EXPECT_DOUBLE_EQ(*none.zfw, 61000.0);
    EXPECT_DOUBLE_EQ(*none.tow, 70000.0);
    EXPECT_DOUBLE_EQ(*none.fuel, 9000.0);
    EXPECT_DOUBLE_EQ(*none.dow, 45000.0);
    EXPECT_TRUE(none.fromPlan.empty());
    // a plan with the ZFW only: the rest stays the aircraft's
    domain::FlightPlan partial;
    partial.estZfwKg = 57300.0;
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &partial);
    EXPECT_DOUBLE_EQ(*sheet.zfw, 57300.0);
    EXPECT_DOUBLE_EQ(*sheet.tow, 70000.0);
    EXPECT_DOUBLE_EQ(*sheet.fuel, 9000.0);
    EXPECT_DOUBLE_EQ(*sheet.dow, 45000.0);
    EXPECT_DOUBLE_EQ(*sheet.maxZfw, b38m::limits::MaxZeroFuelWeight);
    EXPECT_FALSE(sheet.law);
    EXPECT_EQ(sheet.fromPlan, (std::vector<std::string>{"ZFW"}));
}

TEST(LoadSheetFlightPlan, TheLandingWeightIsTakeoffWeightMinusTripWhenThePlanHasNoLandingWeight) {
    auto p = fullPlan();
    p.estLdwKg.reset();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    EXPECT_DOUBLE_EQ(*sheet.law, 65500.0 - 4900.0);  // with the plan's takeoff weight
}

TEST(LoadSheetFlightPlan, TheMacsAndTheTrimAlwaysComeFromTheAircraft) {
    auto sim = aircraft();
    sim.set(var::CgPercent, 24.0);
    const auto p = fullPlan();
    const auto sheet = app::crew::buildLoadSheet(sim, b38m::loadSheetProfile(), &p);
    ASSERT_TRUE(sheet.macTow);
    EXPECT_DOUBLE_EQ(*sheet.macTow, 24.0);
    EXPECT_TRUE(sheet.stabTrim);
    EXPECT_FALSE(sheet.macZfw);  // neither the aircraft nor SimBrief give the CG at zero fuel
}

TEST(LoadSheetFlightPlan, TheSimBriefPassengerWeightIsOptional) {
    auto p = fullPlan();
    p.paxUnitWeightKg.reset();
    const auto sheet = app::crew::buildLoadSheet(aircraft(), b38m::loadSheetProfile(), &p);
    EXPECT_DOUBLE_EQ(*sheet.paxWeight, 160 * b38m::limits::PassengerWeight);
}
