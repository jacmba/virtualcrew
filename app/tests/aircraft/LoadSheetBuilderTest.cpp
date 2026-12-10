// The load sheet computed from what the simulator tells.

#include <gtest/gtest.h>

#include <string>

#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/B38mLoadSheet.h"
#include "domain/VariableReader.h"

using namespace vc;
namespace var = b38m::var;

namespace {

/** A loaded 737-8: crew, 150 passengers in two sections and two holds */
domain::VariableSnapshot loadedAircraft() {
    domain::VariableSnapshot sim;
    sim.set(var::TotalWeight, 70000.0);
    sim.set(var::EmptyWeight, 45000.0);
    sim.set(var::FuelQuantity, 9000.0);
    sim.set(var::MaxGrossWeight, 82000.0);
    sim.set(var::CgPercent, 24.0);
    sim.set(var::PayloadStationCount, 6);
    const struct { const char* name; double kg; } stations[] = {
        {"PILOT", 80.0}, {"COPILOT", 85.0}, {"ECONOMY FWD", 5040.0}, {"ECONOMY AFT", 7560.0},
        {"CARGO FWD", 1100.0}, {"CARGO AFT", 1135.0},
    };
    for (std::size_t i = 0; i < 6; ++i) {
        sim.set(var::PayloadStationWeight[i], stations[i].kg);
        sim.setText(var::PayloadStationName[i], stations[i].name);
    }
    sim.set(var::ZuluYear, 2026);
    sim.set(var::ZuluMonth, 12);
    sim.set(var::ZuluDay, 9);
    sim.set(var::ZuluTime, 10 * 3600 + 25 * 60 + 30);
    sim.setText(var::AtcId, "  EC-ABC ");
    sim.setText(var::AtcAirline, "Vueling");
    sim.setText(var::AtcFlightNumber, "1234");
    return sim;
}

}  // namespace

TEST(LoadSheetBuilder, PassengersCargoAndTheWeights) {
    const auto sheet = b38m::buildLoadSheet(loadedAircraft());
    EXPECT_EQ(sheet.aircraftType, "B737-8");
    ASSERT_TRUE(sheet.pax);
    EXPECT_EQ(*sheet.pax, 150);  // (5040 + 7560) / 84
    EXPECT_DOUBLE_EQ(*sheet.paxWeight, 12600.0);
    EXPECT_DOUBLE_EQ(*sheet.cargo, 2235.0);
    EXPECT_DOUBLE_EQ(*sheet.dow, 45000.0 + 80.0 + 85.0);  // the empty weight and the crew stations
    EXPECT_DOUBLE_EQ(*sheet.zfw, 61000.0);                 // total weight - fuel
    EXPECT_DOUBLE_EQ(*sheet.tow, 70000.0);
    EXPECT_DOUBLE_EQ(*sheet.fuel, 9000.0);
    EXPECT_DOUBLE_EQ(*sheet.trafficLoad, 61000.0 - 45165.0);
    ASSERT_EQ(sheet.paxZones.size(), 2u);
    EXPECT_EQ(sheet.paxZones[0].name, "ECONOMY FWD");
    EXPECT_EQ(sheet.paxZones[0].pax, 60);
    EXPECT_EQ(sheet.paxZones[1].pax, 90);
    ASSERT_EQ(sheet.cargoZones.size(), 2u);
    EXPECT_EQ(sheet.cargoZones[1].name, "CARGO AFT");
}

TEST(LoadSheetBuilder, LimitsUnderloadAndTheUnknownLandingWeight) {
    const auto sheet = b38m::buildLoadSheet(loadedAircraft());
    EXPECT_DOUBLE_EQ(*sheet.maxTow, 82000.0);  // the simulator's own maximum
    EXPECT_DOUBLE_EQ(*sheet.maxZfw, b38m::limits::MaxZeroFuelWeight);
    EXPECT_DOUBLE_EQ(*sheet.maxLaw, b38m::limits::MaxLandingWeight);
    // there is no flight plan: no trip fuel, no landing weight
    EXPECT_FALSE(sheet.tripFuel);
    EXPECT_FALSE(sheet.law);
    // margins: ZFW 65952 - 61000 = 4952, TOW 82000 - 70000 = 12000
    EXPECT_DOUBLE_EQ(*sheet.underload, 4952.0);
    EXPECT_EQ(sheet.limitingWeight, "ZFW");
}

TEST(LoadSheetBuilder, UsesThePublishedMaximumTakeoffWeightWhenTheSimulatorGivesNone) {
    auto sim = loadedAircraft();
    sim.set(var::MaxGrossWeight, 0.0);
    EXPECT_DOUBLE_EQ(*b38m::buildLoadSheet(sim).maxTow, b38m::limits::MaxTakeoffWeight);
    sim.set(var::MaxGrossWeight, 1000.0);  // not the weight of a 737
    EXPECT_DOUBLE_EQ(*b38m::buildLoadSheet(sim).maxTow, b38m::limits::MaxTakeoffWeight);
}

TEST(LoadSheetBuilder, OverloadIsANegativeUnderload) {
    auto sim = loadedAircraft();
    sim.set(var::TotalWeight, 83000.0);  // 63000 kg zero fuel (margin 2952 kg) but 1000 kg over the maximum takeoff weight
    sim.set(var::FuelQuantity, 20000.0);
    const auto sheet = b38m::buildLoadSheet(sim);
    EXPECT_EQ(sheet.limitingWeight, "TOW");
    EXPECT_DOUBLE_EQ(*sheet.underload, -1000.0);
}

TEST(LoadSheetBuilder, BalanceAndTheApproximateStabilizerTrim) {
    const auto sheet = b38m::buildLoadSheet(loadedAircraft());
    EXPECT_DOUBLE_EQ(*sheet.macTow, 24.0);
    EXPECT_FALSE(sheet.macZfw);  // the simulator only knows the current CG
    ASSERT_TRUE(sheet.stabTrim);
    EXPECT_DOUBLE_EQ(*sheet.stabTrim, 4.25);  // 8.7 - 0.185 * 24 = 4.26, in quarters of a unit
    EXPECT_GT(b38m::approximateStabTrim(10.0), b38m::approximateStabTrim(30.0));  // forward CG, more nose-up trim
    EXPECT_GE(b38m::approximateStabTrim(0.5), 0.25);
    EXPECT_LE(b38m::approximateStabTrim(100.0), 8.5);
}

TEST(LoadSheetBuilder, RegistrationFlightAndDate) {
    const auto sheet = b38m::buildLoadSheet(loadedAircraft());
    EXPECT_EQ(sheet.registration, "EC-ABC");  // trimmed
    EXPECT_EQ(sheet.airline, "Vueling");
    EXPECT_EQ(sheet.flightNumber, "1234");
    EXPECT_EQ(sheet.year, 2026);
    EXPECT_EQ(sheet.month, 12);
    EXPECT_EQ(sheet.day, 9);
    EXPECT_EQ(sheet.zuluMinutes, 10 * 60 + 25);
}

TEST(LoadSheetBuilder, WhatTheSimulatorDoesNotGiveIsNeverInvented) {
    domain::VariableSnapshot nothing;
    const auto sheet = b38m::buildLoadSheet(nothing);
    EXPECT_FALSE(sheet.registration);
    EXPECT_FALSE(sheet.airline);
    EXPECT_FALSE(sheet.flightNumber);
    EXPECT_FALSE(sheet.year);
    EXPECT_FALSE(sheet.zuluMinutes);
    EXPECT_FALSE(sheet.dow);
    EXPECT_FALSE(sheet.pax);
    EXPECT_FALSE(sheet.cargo);
    EXPECT_FALSE(sheet.trafficLoad);
    EXPECT_FALSE(sheet.zfw);
    EXPECT_FALSE(sheet.tow);
    EXPECT_FALSE(sheet.fuel);
    EXPECT_FALSE(sheet.macTow);
    EXPECT_FALSE(sheet.stabTrim);
    EXPECT_FALSE(sheet.underload);
    EXPECT_TRUE(sheet.paxZones.empty());
}

TEST(LoadSheetBuilder, WithoutNamedStationsThePassengersAreNotGuessed) {
    auto sim = loadedAircraft();
    sim.setText(var::PayloadStationName[3], "");  // a station the simulator does not name
    const auto sheet = b38m::buildLoadSheet(sim);
    EXPECT_FALSE(sheet.pax);
    EXPECT_FALSE(sheet.cargo);
    EXPECT_TRUE(sheet.paxZones.empty());
    EXPECT_TRUE(sheet.cargoZones.empty());
    // the totals do not depend on the stations
    EXPECT_DOUBLE_EQ(*sheet.zfw, 61000.0);
    EXPECT_DOUBLE_EQ(*sheet.tow, 70000.0);
    EXPECT_DOUBLE_EQ(*sheet.dow, 45000.0);
}

TEST(LoadSheetBuilder, ImplausibleValuesAreMissing) {
    auto sim = loadedAircraft();
    sim.set(var::CgPercent, 250.0);
    sim.set(var::FuelQuantity, std::nan(""));
    const auto sheet = b38m::buildLoadSheet(sim);
    EXPECT_FALSE(sheet.macTow);
    EXPECT_FALSE(sheet.stabTrim);
    EXPECT_FALSE(sheet.fuel);
    EXPECT_FALSE(sheet.zfw);
    EXPECT_TRUE(sheet.tow);
}

TEST(LoadSheetBuilder, StationsAreClassifiedByTheirName) {
    using app::crew::StationKind;
    EXPECT_EQ(app::crew::classifyStation("Captain"), StationKind::Crew);
    EXPECT_EQ(app::crew::classifyStation("CO-PILOT"), StationKind::Crew);
    EXPECT_EQ(app::crew::classifyStation("Forward cargo hold"), StationKind::Cargo);
    EXPECT_EQ(app::crew::classifyStation("BAGGAGE 2"), StationKind::Cargo);
    EXPECT_EQ(app::crew::classifyStation("Rows 1-10"), StationKind::Passengers);
    EXPECT_EQ(app::crew::classifyStation("  "), StationKind::Unknown);
}
