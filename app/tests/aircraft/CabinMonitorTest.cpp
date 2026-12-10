// The flight attendant of the 737 MAX module: when each interphone call and cabin announcement happens.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/flows/B38mFlows.h"
#include "aircraft/b38m/B38mCabinFacts.h"
#include "application/crew/CabinMonitor.h"
#include "domain/SessionVariables.h"
#include "fakes/Fakes.h"

using namespace vc;
using domain::FlightPhase;
namespace var = b38m::var;

namespace {

/** The crew state seen by the monitor: only what it reads is settable */
class StubCrew final : public domain::CrewState {
public:
    [[nodiscard]] FlightPhase phase() const override { return phaseValue; }
    [[nodiscard]] domain::TimeMs preflightElapsedMs() const override { return elapsed; }
    [[nodiscard]] bool isPreflightComplete() const override { return false; }
    [[nodiscard]] bool isChecklistDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isChecklistRunning() const override { return false; }
    [[nodiscard]] bool isFlowDone(const std::string& id) const override { return doneFlows.contains(id); }
    [[nodiscard]] bool isFlowStarted(const std::string& id) const override { return doneFlows.contains(id); }
    [[nodiscard]] bool isCheckDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isCheckRunning() const override { return false; }
    [[nodiscard]] bool isBriefingDone(domain::BriefingKind) const override { return false; }
    [[nodiscard]] const domain::ProcedureRunner* procedure(const std::string&) const override { return nullptr; }
    [[nodiscard]] bool busy() const override { return false; }

    FlightPhase phaseValue = FlightPhase::Preflight;
    domain::TimeMs elapsed = 0;
    std::set<std::string> doneFlows;
};

class CabinMonitorTest : public ::testing::Test {
protected:
    CabinMonitorTest() {
        aircraft.set(var::OnGround, 1);
        aircraft.set(var::IndicatedAltitude, 600);
        aircraft.set(var::VerticalSpeed, 0);
        aircraft.set(var::GroundSpeed, 0);
        aircraft.set(var::FlapsHandleIndex, 0);
        aircraft.set(var::GearHandleDown, 1);
    }

    /** What the monitor says at the time `now`, as "TAG:phrase" */
    std::vector<std::string> update(domain::TimeMs at) {
        now = at;
        std::vector<std::string> said;
        for (const auto& utterance : monitor.update({now, aircraft, crew}).speech) {
            said.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
        }
        return said;
    }

    static bool contains(const std::vector<std::string>& list, const std::string& value) {
        return std::find(list.begin(), list.end(), value) != list.end();
    }

    app::crew::CabinMonitor monitor{std::make_shared<b38m::B38mCabinFacts>()};
    StubCrew crew;
    domain::VariableSnapshot aircraft;
    domain::TimeMs now = 0;
};

using Said = std::vector<std::string>;

}  // namespace

TEST_F(CabinMonitorTest, CabinReadyFiveMinutesIntoThePreflightWithTheDoorKnockAndTheCaptainsApproval) {
    crew.elapsed = app::crew::CABIN_READY_AT_MS - 1;
    EXPECT_TRUE(update(1000).empty());
    crew.elapsed = app::crew::CABIN_READY_AT_MS;
    EXPECT_EQ(update(2000), (Said{"FX:doorKnock", "FA:attendantCabinReady", "PF:boardingApproved"}));
    // once
    EXPECT_TRUE(update(3000).empty());
}

TEST_F(CabinMonitorTest, BoardingAnnouncementTwentyMinutesIntoThePreflightOnTheCabinChannel) {
    crew.elapsed = app::crew::BOARDING_WELCOME_AT_MS;
    const auto said = update(0);
    EXPECT_TRUE(contains(said, "PA:attendantBoardingWelcome"));
    EXPECT_TRUE(contains(said, "FX:paChime"));
    for (const auto& utterance : monitor.update({1000, aircraft, crew}).speech) {
        ADD_FAILURE() << "repeated " << utterance.phrase;
    }
}

TEST_F(CabinMonitorTest, PaLinesAreOnTheCabinChannelAndInterphoneLinesInTheCockpit) {
    crew.elapsed = app::crew::BOARDING_WELCOME_AT_MS;
    crew.doneFlows.insert(b38m::flow::PedestalPreflight);
    for (const auto& utterance : monitor.update({0, aircraft, crew}).speech) {
        const bool pa = utterance.phrase == "attendantBoardingWelcome" || utterance.phrase == "attendantDoorsArm" ||
                        utterance.phrase == "paChime";
        EXPECT_EQ(utterance.channel, pa ? domain::Channel::Cabin : domain::Channel::Cockpit) << utterance.phrase;
    }
}

TEST_F(CabinMonitorTest, DoorsArmedWhenThePedestalFlowIsDoneThenTheInterphoneCallAfterTwelveSeconds) {
    EXPECT_TRUE(update(1000).empty());
    crew.doneFlows.insert(b38m::flow::PedestalPreflight);
    EXPECT_EQ(update(2000), (Said{"FX:paChime", "PA:attendantDoorsArm"}));
    EXPECT_TRUE(update(2000 + app::crew::DOORS_ARMED_DELAY_MS - 100).empty());
    EXPECT_EQ(update(2000 + app::crew::DOORS_ARMED_DELAY_MS), (Said{"FX:interphoneChime", "FA:attendantDoorsArmed", "PF:thankYou"}));
    EXPECT_TRUE(update(60000).empty());
}

TEST_F(CabinMonitorTest, DoorsAreClosedWithThePaAndTheJetwayGoesAwayLaterWhenADoorWasOpen) {
    using domain::CockpitAction;
    aircraft.set(var::DoorOpen[0], 1.0);
    aircraft.set(var::DoorOpen[2], 0.4);
    crew.doneFlows.insert(b38m::flow::PedestalPreflight);
    const auto first = monitor.update({2000, aircraft, crew});
    // one event closes every door (it never opens one), in the same tick as the PA
    EXPECT_EQ(first.actions, (domain::CockpitActions{CockpitAction::keyEvent("CLOSE_AIRCRAFT_DOORS", 0.0, 0.0)}));
    ASSERT_FALSE(first.speech.empty());
    EXPECT_EQ(first.speech.back().phrase, "attendantDoorsArm");
    // the jetway goes away a few seconds later, once
    EXPECT_TRUE(monitor.update({2000 + app::crew::JETWAY_REMOVAL_DELAY_MS - 1, aircraft, crew}).actions.empty());
    const auto later = monitor.update({2000 + app::crew::JETWAY_REMOVAL_DELAY_MS, aircraft, crew});
    EXPECT_EQ(later.actions, (domain::CockpitActions{CockpitAction::keyEvent("TOGGLE_JETWAY")}));
    EXPECT_TRUE(monitor.update({60000, aircraft, crew}).actions.empty());
    // the boarding stairs are never toggled
    for (const auto& action : first.actions) {
        EXPECT_NE(action.name, "TOGGLE_RAMPTRUCK");
    }
}

TEST_F(CabinMonitorTest, NothingIsToggledWhenEveryDoorIsAlreadyClosedOrUnknown) {
    crew.doneFlows.insert(b38m::flow::PedestalPreflight);
    for (const auto& door : var::DoorOpen) {
        aircraft.set(door, 0.0);
    }
    EXPECT_TRUE(monitor.update({0, aircraft, crew}).actions.empty());
    EXPECT_TRUE(monitor.update({app::crew::JETWAY_REMOVAL_DELAY_MS + 1000, aircraft, crew}).actions.empty());

    // variables not read yet (NaN): nothing either
    app::crew::CabinMonitor unknown{std::make_shared<b38m::B38mCabinFacts>()};
    domain::VariableSnapshot nothing;
    EXPECT_TRUE(unknown.update({0, nothing, crew}).actions.empty());
}

TEST_F(CabinMonitorTest, DoorsAndJetwayAreLeftAloneWithTheCabinCrewSettingOff) {
    aircraft.set(domain::session::CabinCrewEnabled, 0);
    aircraft.set(var::DoorOpen[0], 1.0);
    crew.doneFlows.insert(b38m::flow::PedestalPreflight);
    EXPECT_TRUE(monitor.update({0, aircraft, crew}).actions.empty());
    EXPECT_TRUE(monitor.update({60000, aircraft, crew}).actions.empty());
}

TEST_F(CabinMonitorTest, SafetyDemonstrationWithTheFirstEngineStartAndTheDimmedLightsAtNightOnly) {
    crew.phaseValue = FlightPhase::BeforeStart;
    EXPECT_TRUE(update(0).empty());
    crew.phaseValue = FlightPhase::EngineStart;
    aircraft.set(var::TimeOfDay, 1);  // day
    EXPECT_EQ(update(1000), (Said{"FX:paChime", "PA:attendantSafetyDemo"}));
    EXPECT_TRUE(update(2000).empty());

    app::crew::CabinMonitor nightMonitor{std::make_shared<b38m::B38mCabinFacts>()};
    aircraft.set(var::TimeOfDay, 3);
    Said night;
    for (const auto& utterance : nightMonitor.update({0, aircraft, crew}).speech) {
        night.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
    }
    EXPECT_EQ(night, (Said{"FX:paChime", "PA:attendantSafetyDemo", "PA:attendantDimLights"}));
}

TEST_F(CabinMonitorTest, CabinSecureWhenTaxiingOnceTheDemonstrationIsOver) {
    crew.phaseValue = FlightPhase::Taxi;
    aircraft.set(var::GroundSpeed, 15);
    aircraft.set(domain::session::CabinBusy, 1);  // the demonstration is still playing
    EXPECT_TRUE(update(0).empty());
    aircraft.set(domain::session::CabinBusy, 0);
    EXPECT_EQ(update(1000), (Said{"FX:interphoneChime", "FA:attendantCabinSecure", "PM:foThanks", "PM:cabinSecure"}));
    EXPECT_TRUE(update(2000).empty());
}

TEST_F(CabinMonitorTest, CabinSecureNeedsTheAircraftToMoveInTheTaxiPhase) {
    crew.phaseValue = FlightPhase::Taxi;
    aircraft.set(var::GroundSpeed, 1);
    EXPECT_TRUE(update(0).empty());
    aircraft.set(var::GroundSpeed, 5);
    EXPECT_TRUE(contains(update(100), "FA:attendantCabinSecure"));
}

TEST_F(CabinMonitorTest, CabinSecureStillComesAtTheHoldingPointAndNotAfterTheGoAround) {
    crew.phaseValue = FlightPhase::BeforeTakeoff;
    EXPECT_TRUE(contains(update(0), "FA:attendantCabinSecure"));
    // a go-around or a rejected takeoff does not repeat the preflight events
    crew.phaseValue = FlightPhase::GoAround;
    EXPECT_TRUE(update(100000).empty());
    crew.phaseValue = FlightPhase::Taxi;
    aircraft.set(var::GroundSpeed, 10);
    EXPECT_TRUE(update(200000).empty());
}

TEST_F(CabinMonitorTest, SeatBeltAdviceClimbingThroughTenThousandFeetOnce) {
    aircraft.set(var::OnGround, 0);
    crew.phaseValue = FlightPhase::Climb;
    aircraft.set(var::VerticalSpeed, 2000);
    aircraft.set(var::IndicatedAltitude, 9900);
    EXPECT_TRUE(update(0).empty());
    aircraft.set(var::IndicatedAltitude, 10100);
    EXPECT_EQ(update(1000), (Said{"FX:paChime", "PA:attendantSeatbeltAdvice"}));
    EXPECT_TRUE(update(2000).empty());
}

TEST_F(CabinMonitorTest, ServiceStartsInTheCruiseOrAboveTwentyFiveThousandFeetWhicheverIsFirst) {
    aircraft.set(var::OnGround, 0);
    crew.phaseValue = FlightPhase::Climb;
    aircraft.set(var::VerticalSpeed, 1500);
    aircraft.set(var::IndicatedAltitude, 24900);
    EXPECT_FALSE(contains(update(0), "PA:attendantServiceStart"));
    aircraft.set(var::IndicatedAltitude, 25100);
    EXPECT_TRUE(contains(update(1000), "PA:attendantServiceStart"));
    EXPECT_FALSE(contains(update(2000), "PA:attendantServiceStart"));

    app::crew::CabinMonitor other{std::make_shared<b38m::B38mCabinFacts>()};
    crew.phaseValue = FlightPhase::Cruise;
    aircraft.set(var::IndicatedAltitude, 21000);
    Said said;
    for (const auto& utterance : other.update({0, aircraft, crew}).speech) {
        said.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
    }
    EXPECT_TRUE(contains(said, "PA:attendantServiceStart"));
}

TEST_F(CabinMonitorTest, DescentAnnouncementBelowTwentyThousandFeetWhileDescending) {
    aircraft.set(var::OnGround, 0);
    crew.phaseValue = FlightPhase::Descent;
    aircraft.set(var::VerticalSpeed, -2000);
    aircraft.set(var::IndicatedAltitude, 21000);
    EXPECT_TRUE(update(0).empty());
    aircraft.set(var::IndicatedAltitude, 19900);
    EXPECT_EQ(update(1000), (Said{"FX:paChime", "PA:attendantDescent"}));
    EXPECT_TRUE(update(2000).empty());
}

TEST_F(CabinMonitorTest, LandingInTwoMinutesWithTheGearDownOnEveryApproach) {
    aircraft.set(var::OnGround, 0);
    crew.phaseValue = FlightPhase::Approach;
    aircraft.set(var::GearHandleDown, 0);
    aircraft.set(var::IndicatedAltitude, 5000);
    aircraft.set(var::VerticalSpeed, -700);
    EXPECT_FALSE(contains(update(0), "PM:foLandingTwoMinutes"));
    aircraft.set(var::GearHandleDown, 1);
    EXPECT_TRUE(contains(update(1000), "PM:foLandingTwoMinutes"));
    EXPECT_FALSE(contains(update(2000), "PM:foLandingTwoMinutes"));

    // go-around and a new approach
    crew.phaseValue = FlightPhase::GoAround;
    update(3000);
    crew.phaseValue = FlightPhase::Climb;
    update(4000);
    crew.phaseValue = FlightPhase::Approach;
    EXPECT_TRUE(contains(update(5000), "PM:foLandingTwoMinutes"));
}

TEST_F(CabinMonitorTest, ArrivalWelcomeAfterLandingWithFlapsUpBelowThirtyKnots) {
    crew.phaseValue = FlightPhase::AfterLanding;
    aircraft.set(var::FlapsHandleIndex, 5);
    aircraft.set(var::GroundSpeed, 20);
    EXPECT_TRUE(update(0).empty());
    aircraft.set(var::FlapsHandleIndex, 0);
    aircraft.set(var::GroundSpeed, 40);
    EXPECT_TRUE(update(1000).empty());
    aircraft.set(var::GroundSpeed, 20);
    EXPECT_EQ(update(2000), (Said{"FX:paChime", "PA:attendantArrivalWelcome"}));
    EXPECT_TRUE(update(3000).empty());
}

TEST_F(CabinMonitorTest, NothingHappensWithTheCabinCrewSettingOffAndInIdle) {
    aircraft.set(domain::session::CabinCrewEnabled, 0);
    crew.elapsed = app::crew::BOARDING_WELCOME_AT_MS;
    crew.doneFlows.insert(b38m::flow::PedestalPreflight);
    EXPECT_TRUE(update(0).empty());
    crew.phaseValue = FlightPhase::EngineStart;
    EXPECT_TRUE(update(100000).empty());
    crew.phaseValue = FlightPhase::Taxi;
    aircraft.set(var::GroundSpeed, 20);
    EXPECT_TRUE(update(200000).empty());

    // the cockpit replies are tied to the calls: with the setting on again, the events whose moment has come happen
    aircraft.set(domain::session::CabinCrewEnabled, 1);
    EXPECT_TRUE(contains(update(300000), "FA:attendantCabinSecure"));

    app::crew::CabinMonitor idle{std::make_shared<b38m::B38mCabinFacts>()};
    crew.phaseValue = FlightPhase::Idle;
    EXPECT_TRUE(idle.update({0, aircraft, crew}).speech.empty());
}

TEST_F(CabinMonitorTest, ResetStartsANewFlight) {
    crew.elapsed = app::crew::CABIN_READY_AT_MS;
    EXPECT_FALSE(update(0).empty());
    EXPECT_TRUE(update(100).empty());
    monitor.reset();
    EXPECT_FALSE(update(200).empty());
}
