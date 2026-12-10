// The shared dispatcher and load sheet driven by the profile of an imaginary aircraft (an A320-like one, no 737 variable).

#include <gtest/gtest.h>

#include <string>

#include "application/crew/CrewVariables.h"
#include "application/crew/DispatcherMonitor.h"
#include "application/crew/LoadSheetBuilder.h"
#include "domain/SessionVariables.h"
#include "domain/VariableReader.h"

using namespace vc;
using domain::FlightPhase;
namespace var = app::crew::var;

namespace {

app::crew::LoadSheetProfile a320Profile() {
    app::crew::LoadSheetProfile profile;
    profile.aircraftType = "A320";
    profile.maxZeroFuelWeight = 62500.0;
    profile.maxLandingWeight = 66000.0;
    profile.maxTakeoffWeight = 78000.0;
    profile.minPlausibleMtow = 40000.0;
    profile.passengerWeight = 100.0;
    return profile;
}

domain::VariableSnapshot loaded() {
    domain::VariableSnapshot sim;
    sim.set(var::TotalWeight, 64000.0);
    sim.set(var::EmptyWeight, 42000.0);
    sim.set(var::FuelQuantity, 8000.0);
    sim.set(var::CgPercent, 27.0);
    sim.set(var::PayloadStationCount, 3);
    sim.set(var::PayloadStationWeight[0], 90.0);
    sim.setText(var::PayloadStationName[0], "PILOT");
    sim.set(var::PayloadStationWeight[1], 10000.0);
    sim.setText(var::PayloadStationName[1], "CABIN");
    sim.set(var::PayloadStationWeight[2], 3000.0);
    sim.setText(var::PayloadStationName[2], "CARGO");
    sim.setText(var::AtcId, "EC-XYZ");
    return sim;
}

class StubCrew final : public domain::CrewState {
public:
    [[nodiscard]] FlightPhase phase() const override { return phaseValue; }
    [[nodiscard]] domain::TimeMs preflightElapsedMs() const override { return elapsed; }
    [[nodiscard]] bool isPreflightComplete() const override { return false; }
    [[nodiscard]] bool isChecklistDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isChecklistRunning() const override { return false; }
    [[nodiscard]] bool isFlowDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isFlowStarted(const std::string&) const override { return false; }
    [[nodiscard]] bool isCheckDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isCheckRunning() const override { return false; }
    [[nodiscard]] bool isBriefingDone(domain::BriefingKind) const override { return false; }
    [[nodiscard]] const domain::ProcedureRunner* procedure(const std::string&) const override { return nullptr; }
    [[nodiscard]] bool busy() const override { return false; }

    FlightPhase phaseValue = FlightPhase::Preflight;
    domain::TimeMs elapsed = 0;
};

}  // namespace

TEST(SharedLoadSheet, TheProfileGivesTheTypeTheLimitsAndThePassengerWeight) {
    const auto sheet = app::crew::buildLoadSheet(loaded(), a320Profile());
    EXPECT_EQ(sheet.aircraftType, "A320");
    EXPECT_EQ(sheet.registration, std::optional<std::string>("EC-XYZ"));
    ASSERT_TRUE(sheet.pax);
    EXPECT_EQ(*sheet.pax, 100);  // 10000 / 100 kg
    EXPECT_DOUBLE_EQ(*sheet.cargo, 3000.0);
    EXPECT_DOUBLE_EQ(*sheet.dow, 42090.0);
    EXPECT_DOUBLE_EQ(*sheet.zfw, 56000.0);
    EXPECT_DOUBLE_EQ(*sheet.maxZfw, 62500.0);
    EXPECT_DOUBLE_EQ(*sheet.maxLaw, 66000.0);
    EXPECT_DOUBLE_EQ(*sheet.maxTow, 78000.0);  // no maximum weight in the simulator: the published one
}

TEST(SharedLoadSheet, AMaximumWeightOfTheSimulatorBelowThePlausibleOneIsIgnored) {
    auto sim = loaded();
    sim.set(var::MaxGrossWeight, 30000.0);
    EXPECT_DOUBLE_EQ(*app::crew::buildLoadSheet(sim, a320Profile()).maxTow, 78000.0);
    sim.set(var::MaxGrossWeight, 77000.0);
    EXPECT_DOUBLE_EQ(*app::crew::buildLoadSheet(sim, a320Profile()).maxTow, 77000.0);
}

TEST(SharedLoadSheet, WithoutATrimTableTheSheetHasNoTrim) {
    EXPECT_FALSE(app::crew::buildLoadSheet(loaded(), a320Profile()).stabTrim);
    auto profile = a320Profile();
    profile.stabTrim = [](double) { return 1.5; };
    const auto sheet = app::crew::buildLoadSheet(loaded(), profile);
    ASSERT_TRUE(sheet.stabTrim);
    EXPECT_DOUBLE_EQ(*sheet.stabTrim, 1.5);
}

TEST(SharedLoadSheet, TheSharedVariableListHasEveryVariableTheBuilderReads) {
    const auto specs = app::crew::loadSheetVariables();
    const auto has = [&specs](std::string_view name) {
        for (const auto& spec : specs) {
            if (spec.name == name) {
                return true;
            }
        }
        return false;
    };
    for (const auto name : {var::TotalWeight, var::EmptyWeight, var::MaxGrossWeight, var::CgPercent,
                            var::PayloadStationCount, var::ZuluYear, var::ZuluMonth, var::ZuluDay, var::ZuluTime,
                            var::AtcId, var::AtcAirline, var::AtcFlightNumber, var::PayloadStationWeight[19],
                            var::PayloadStationName[19]}) {
        EXPECT_TRUE(has(name)) << name;
    }
}

TEST(SharedDispatcher, BringsTheSheetOfTheAircraftProfileFifteenMinutesIn) {
    app::crew::DispatcherMonitor monitor{a320Profile()};
    StubCrew crew;
    auto aircraft = loaded();
    crew.elapsed = app::crew::DISPATCHER_AT_MS - 1;
    EXPECT_TRUE(monitor.update({0, aircraft, crew}).empty());
    crew.elapsed = app::crew::DISPATCHER_AT_MS;
    const auto output = monitor.update({1000, aircraft, crew});
    ASSERT_EQ(output.speech.size(), 3u);
    ASSERT_TRUE(output.loadSheet);
    EXPECT_EQ(output.loadSheet->aircraftType, "A320");
    EXPECT_TRUE(monitor.update({2000, aircraft, crew}).empty());
    monitor.reset();
    EXPECT_TRUE(monitor.update({3000, aircraft, crew}).loadSheet);  // the profile survives the reset
}
