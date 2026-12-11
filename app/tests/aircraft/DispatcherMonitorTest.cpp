// The dispatcher of the 737 MAX module: when he brings the load sheet.

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/B38mLoadSheet.h"
#include "application/crew/DispatcherMonitor.h"
#include "domain/LoadSheet.h"
#include "domain/SessionVariables.h"
#include "fakes/Fakes.h"

using namespace vc;
using domain::FlightPhase;
namespace var = b38m::var;

namespace {

class StubCrew final : public domain::CrewState {
public:
    [[nodiscard]] FlightPhase phase() const override { return phaseValue; }
    [[nodiscard]] domain::TimeMs preflightElapsedMs() const override { return elapsed; }
    [[nodiscard]] domain::TimeMs preflightDurationMs() const override { return duration; }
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
    domain::TimeMs duration = 0;
};

class DispatcherMonitorTest : public ::testing::Test {
protected:
    DispatcherMonitorTest() {
        aircraft.set(var::TotalWeight, 70000);
        aircraft.set(var::EmptyWeight, 45000);
        aircraft.set(var::FuelQuantity, 9000);
    }

    domain::CrewOutput update(domain::TimeMs at) { return monitor.update({at, aircraft, crew}); }

    static std::vector<std::string> said(const domain::CrewOutput& output) {
        std::vector<std::string> list;
        for (const auto& utterance : output.speech) {
            list.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
        }
        return list;
    }

    app::crew::DispatcherMonitor monitor{b38m::loadSheetProfile()};
    StubCrew crew;
    domain::VariableSnapshot aircraft;
};

using Said = std::vector<std::string>;

}  // namespace

TEST_F(DispatcherMonitorTest, ComesFifteenMinutesIntoThePreflightWithTheDoorKnockAndTheSheetOnce) {
    EXPECT_EQ(app::crew::DISPATCHER_AT_MS, 15 * 60 * 1000);
    crew.elapsed = app::crew::DISPATCHER_AT_MS - 1;
    EXPECT_TRUE(update(1000).empty());
    crew.elapsed = app::crew::DISPATCHER_AT_MS;
    const auto output = update(2000);
    EXPECT_EQ(said(output), (Said{"FX:doorKnock", "DI:dispatcherLoadSheet", "PF:thankYou"}));
    ASSERT_TRUE(output.loadSheet.has_value());
    EXPECT_EQ(output.loadSheet->tow, 70000.0);
    // once
    EXPECT_TRUE(update(3000).empty());
    crew.elapsed += 60000;
    EXPECT_TRUE(update(4000).empty());
}

TEST_F(DispatcherMonitorTest, TheThirtyMinutePreflightKeepsFifteenMinutes) {
    crew.duration = 30 * 60 * 1000;
    crew.elapsed = 15 * 60 * 1000 - 1;
    EXPECT_TRUE(update(1000).empty());
    crew.elapsed = 15 * 60 * 1000;
    EXPECT_FALSE(update(2000).empty());
}

TEST_F(DispatcherMonitorTest, TheTwentyMinutePreflightBringsHimTenMinutesIn) {
    crew.duration = 20 * 60 * 1000;
    crew.elapsed = 10 * 60 * 1000 - 1;
    EXPECT_TRUE(update(1000).empty());
    crew.elapsed = 10 * 60 * 1000;
    EXPECT_EQ(said(update(2000)), (Said{"FX:doorKnock", "DI:dispatcherLoadSheet", "PF:thankYou"}));
}

TEST_F(DispatcherMonitorTest, TheDispatcherIsNotATalkingCabinCrew) {
    crew.elapsed = app::crew::DISPATCHER_AT_MS;
    for (const auto& utterance : update(0).speech) {
        EXPECT_EQ(utterance.channel, domain::Channel::Cockpit) << utterance.phrase;
        if (utterance.phrase == "doorKnock") {
            EXPECT_EQ(utterance.speaker, domain::Speaker::Effect);
        } else if (utterance.phrase == domain::LOAD_SHEET_ACK_PHRASE) {
            EXPECT_EQ(utterance.speaker, domain::Speaker::Crew);
            EXPECT_EQ(utterance.role, domain::CrewRole::PilotFlying);
        } else {
            EXPECT_EQ(utterance.speaker, domain::Speaker::Dispatcher) << utterance.phrase;
        }
    }
}

TEST_F(DispatcherMonitorTest, OnlyInThePreflight) {
    crew.elapsed = app::crew::DISPATCHER_AT_MS + 1000;
    for (const auto phase : {FlightPhase::Idle, FlightPhase::BeforeStart, FlightPhase::Taxi, FlightPhase::Cruise}) {
        crew.phaseValue = phase;
        EXPECT_TRUE(update(1000).empty());
    }
    crew.phaseValue = FlightPhase::Preflight;
    EXPECT_FALSE(update(2000).empty());
}

TEST_F(DispatcherMonitorTest, SettingOffSilencesHimAndTurningItOnLaterBringsHim) {
    crew.elapsed = app::crew::DISPATCHER_AT_MS + 5000;
    aircraft.set(domain::session::DispatcherEnabled, 0);
    EXPECT_TRUE(update(1000).empty());
    EXPECT_TRUE(update(2000).empty());
    aircraft.set(domain::session::DispatcherEnabled, 1);
    EXPECT_EQ(said(update(3000)), (Said{"FX:doorKnock", "DI:dispatcherLoadSheet", "PF:thankYou"}));
}

TEST_F(DispatcherMonitorTest, ANewFlightBringsANewSheet) {
    crew.elapsed = app::crew::DISPATCHER_AT_MS;
    EXPECT_FALSE(update(1000).empty());
    EXPECT_TRUE(update(2000).empty());
    monitor.reset();
    EXPECT_FALSE(update(3000).empty());
}

TEST_F(DispatcherMonitorTest, TheSheetIsTheSnapshotOfTheMomentHeArrives) {
    crew.elapsed = app::crew::DISPATCHER_AT_MS;
    aircraft.set(var::TotalWeight, 70000);
    const auto output = update(1000);
    aircraft.set(var::TotalWeight, 71500);  // refuelled afterwards: the sheet he brought does not change
    ASSERT_TRUE(output.loadSheet.has_value());
    EXPECT_EQ(output.loadSheet->tow, 70000.0);
}
