// The shared flight attendant driven by a fake CabinFacts: it knows nothing of any aircraft.

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "application/crew/CabinMonitor.h"
#include "domain/SessionVariables.h"
#include "fakes/Fakes.h"

using namespace vc;
using app::crew::CabinSnapshot;
using domain::FlightPhase;

namespace {

/** The crew state seen by the monitor: only what it reads is settable */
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
    /** Duration of the preflight of the aircraft: 0 = none (the absolute times) */
    domain::TimeMs duration = 0;
};

/** The facts of an imaginary aircraft: whatever the test sets */
class FakeFacts final : public app::crew::CabinFacts {
public:
    [[nodiscard]] CabinSnapshot read(const domain::SopContext&) const override { return snapshot; }

    CabinSnapshot snapshot;
};

class SharedCabinMonitorTest : public ::testing::Test {
protected:
    SharedCabinMonitorTest() : facts(std::make_shared<FakeFacts>()), monitor(facts) {}

    domain::CrewOutput run(domain::TimeMs at) { return monitor.update({at, aircraft, crew}); }

    static std::vector<std::string> said(const domain::CrewOutput& output) {
        std::vector<std::string> list;
        for (const auto& utterance : output.speech) {
            list.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
        }
        return list;
    }

    std::shared_ptr<FakeFacts> facts;
    app::crew::CabinMonitor monitor;
    StubCrew crew;
    domain::VariableSnapshot aircraft;  // no variable of any aircraft: only the session settings could be in it
};

using Said = std::vector<std::string>;

}  // namespace

TEST_F(SharedCabinMonitorTest, BoardingIsDrivenByThePreflightClockOnly) {
    crew.elapsed = app::crew::CABIN_READY_AT_MS - 1;
    EXPECT_TRUE(run(0).empty());
    crew.elapsed = app::crew::CABIN_READY_AT_MS;
    EXPECT_EQ(said(run(1000)), (Said{"FX:doorKnock", "FA:attendantCabinReady", "PF:boardingApproved"}));
    EXPECT_TRUE(run(2000).empty());
    crew.elapsed = app::crew::BOARDING_WELCOME_AT_MS;
    EXPECT_EQ(said(run(3000)), (Said{"FX:paChime", "PA:attendantBoardingWelcome"}));
}

TEST_F(SharedCabinMonitorTest, TheThirtyMinutePreflightKeepsTheReferenceTimes) {
    crew.duration = 30 * 60 * 1000;
    crew.elapsed = 5 * 60 * 1000 - 1;
    EXPECT_TRUE(run(0).empty());
    crew.elapsed = 5 * 60 * 1000;
    EXPECT_FALSE(run(1000).empty());
    crew.elapsed = 20 * 60 * 1000 - 1;
    EXPECT_TRUE(run(2000).empty());
    crew.elapsed = 20 * 60 * 1000;
    EXPECT_EQ(said(run(3000)), (Said{"FX:paChime", "PA:attendantBoardingWelcome"}));
}

TEST_F(SharedCabinMonitorTest, TheTwentyMinutePreflightScalesTheBoardingTimes) {
    crew.duration = 20 * 60 * 1000;
    crew.elapsed = 200 * 1000 - 1;  // 3:20
    EXPECT_TRUE(run(0).empty());
    crew.elapsed = 200 * 1000;
    EXPECT_EQ(said(run(1000)), (Said{"FX:doorKnock", "FA:attendantCabinReady", "PF:boardingApproved"}));
    crew.elapsed = 800 * 1000 - 1;  // 13:20
    EXPECT_TRUE(run(2000).empty());
    crew.elapsed = 800 * 1000;
    EXPECT_EQ(said(run(3000)), (Said{"FX:paChime", "PA:attendantBoardingWelcome"}));
}

TEST_F(SharedCabinMonitorTest, CockpitPreparationDoneClosesTheDoorsAndSendsTheJetwayAwayWithStandardKeyEvents) {
    using domain::CockpitAction;
    facts->snapshot.anyDoorOpen = true;
    EXPECT_TRUE(run(1000).empty());
    facts->snapshot.cockpitPreparationDone = true;
    const auto first = run(2000);
    EXPECT_EQ(first.actions, (domain::CockpitActions{CockpitAction::keyEvent("CLOSE_AIRCRAFT_DOORS", 0.0, 0.0)}));
    EXPECT_EQ(said(first), (Said{"FX:paChime", "PA:attendantDoorsArm"}));
    EXPECT_TRUE(run(2000 + app::crew::JETWAY_REMOVAL_DELAY_MS - 1).actions.empty());
    EXPECT_EQ(run(2000 + app::crew::JETWAY_REMOVAL_DELAY_MS).actions,
              (domain::CockpitActions{CockpitAction::keyEvent("TOGGLE_JETWAY")}));
    EXPECT_EQ(said(run(2000 + app::crew::DOORS_ARMED_DELAY_MS)),
              (Said{"FX:interphoneChime", "FA:attendantDoorsArmed", "PF:thankYou"}));
}

TEST_F(SharedCabinMonitorTest, NoDoorOpenNothingToCloseAndNoJetwayToggle) {
    facts->snapshot.cockpitPreparationDone = true;
    const auto first = run(2000);
    EXPECT_TRUE(first.actions.empty());
    EXPECT_EQ(said(first), (Said{"FX:paChime", "PA:attendantDoorsArm"}));
    EXPECT_TRUE(run(2000 + app::crew::JETWAY_REMOVAL_DELAY_MS).actions.empty());
}

TEST_F(SharedCabinMonitorTest, SafetyDemonstrationAtFirstEngineStartAndDimmedLightsOnlyAtNight) {
    crew.phaseValue = FlightPhase::EngineStart;
    EXPECT_EQ(said(run(1000)), (Said{"FX:paChime", "PA:attendantSafetyDemo"}));

    FakeFacts& f = *facts;
    app::crew::CabinMonitor night(facts);
    f.snapshot.night = true;
    EXPECT_EQ(said(night.update({1000, aircraft, crew})),
              (Said{"FX:paChime", "PA:attendantSafetyDemo", "PA:attendantDimLights"}));
}

TEST_F(SharedCabinMonitorTest, CabinSecureOnTheTaxiOnlyAboveTaxiSpeed) {
    crew.phaseValue = FlightPhase::Taxi;
    facts->snapshot.groundSpeed = 2.0;
    EXPECT_TRUE(run(1000).empty());
    facts->snapshot.groundSpeed = 8.0;
    EXPECT_EQ(said(run(2000)), (Said{"FX:interphoneChime", "FA:attendantCabinSecure", "PM:foThanks", "PM:cabinSecure"}));
    EXPECT_TRUE(run(3000).empty());
}

TEST_F(SharedCabinMonitorTest, AnnouncementsOfTheFlightFollowAltitudeAndVerticalSpeed) {
    crew.phaseValue = FlightPhase::Climb;
    facts->snapshot.altitude = 9000;
    facts->snapshot.verticalSpeed = 1800;
    EXPECT_TRUE(run(1000).empty());
    facts->snapshot.altitude = 10100;
    EXPECT_EQ(said(run(2000)), (Said{"FX:paChime", "PA:attendantSeatbeltAdvice"}));
    facts->snapshot.altitude = 25500;
    EXPECT_EQ(said(run(3000)), (Said{"FX:paChime", "PA:attendantServiceStart"}));
    crew.phaseValue = FlightPhase::Descent;
    facts->snapshot.altitude = 19000;
    facts->snapshot.verticalSpeed = -1500;
    EXPECT_EQ(said(run(4000)), (Said{"FX:paChime", "PA:attendantDescent"}));
}

TEST_F(SharedCabinMonitorTest, AnAltitudeTheAircraftCannotTellIsNeverAnAnnouncement) {
    crew.phaseValue = FlightPhase::Climb;
    facts->snapshot.verticalSpeed = 1800;  // altitude stays NaN
    EXPECT_TRUE(run(1000).empty());
}

TEST_F(SharedCabinMonitorTest, GearDownOnTheApproachIsToldOnEveryApproach) {
    crew.phaseValue = FlightPhase::Approach;
    EXPECT_TRUE(run(1000).empty());
    facts->snapshot.gearDown = true;
    EXPECT_EQ(said(run(2000)), (Said{"PM:foLandingTwoMinutes"}));
    EXPECT_TRUE(run(3000).empty());
    crew.phaseValue = FlightPhase::Climb;  // go-around
    run(4000);
    crew.phaseValue = FlightPhase::Approach;
    EXPECT_EQ(said(run(5000)), (Said{"PM:foLandingTwoMinutes"}));
}

TEST_F(SharedCabinMonitorTest, WelcomeAtTheDestinationWithFlapsUpOffTheRunway) {
    crew.phaseValue = FlightPhase::AfterLanding;
    facts->snapshot.flapsUp = false;
    facts->snapshot.groundSpeed = 20.0;
    EXPECT_TRUE(run(1000).empty());
    facts->snapshot.flapsUp = true;
    facts->snapshot.groundSpeed = 35.0;
    EXPECT_TRUE(run(2000).empty());
    facts->snapshot.groundSpeed = 25.0;
    EXPECT_EQ(said(run(3000)), (Said{"FX:paChime", "PA:attendantArrivalWelcome"}));
}

TEST_F(SharedCabinMonitorTest, SettingOffSilencesItAndResetKeepsTheFactsOfTheAircraft) {
    aircraft.set(domain::session::CabinCrewEnabled, 0);
    crew.elapsed = app::crew::CABIN_READY_AT_MS;
    EXPECT_TRUE(run(1000).empty());
    aircraft.set(domain::session::CabinCrewEnabled, 1);
    EXPECT_FALSE(run(2000).empty());
    monitor.reset();
    EXPECT_FALSE(run(3000).empty());  // a new flight: the same facts provider, the boarding again
}
