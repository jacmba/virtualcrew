// The flight plan (SimBrief) in the session: fetched at the start of the flight, waited for by the dispatcher.

#include <gtest/gtest.h>

#include <algorithm>

#include "aircraft/b38m/B38mModule.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/CrewSession.h"
#include "application/crew/DispatcherMonitor.h"
#include "fakes/Fakes.h"
#include "fakes/FlightPlanFakes.h"

using namespace vc;
namespace var = vc::b38m::var;

namespace {

constexpr long long RECEIVED = 1800000000;

app::FlightPlanResult goodPlan(long long ageS = 600, const char* icao = "B38M") {
    domain::FlightPlan plan;
    plan.registration = "EC-OFP";
    plan.aircraftIcao = icao;
    plan.origin = "LEBL";
    plan.destination = "LEMD";
    plan.tripFuelKg = 4200.0;
    plan.generatedUnix = RECEIVED - ageS;
    app::FlightPlanResult result;
    result.plan = plan;
    result.receivedAtUnix = RECEIVED;
    return result;
}

app::FlightPlanResult failure() {
    app::FlightPlanResult result;
    result.error = "timeout";
    return result;
}

class FlightPlanSessionTest : public ::testing::Test {
protected:
    FlightPlanSessionTest() {
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = true;
        settings.stored.simbriefUsername = "pilot name";
        registry.add(std::make_unique<b38m::B38mModule>());
        simulator.identity = app::AircraftIdentity{"TT:ATCCOM.AC_MODEL_B38M.0.text", "BOEING", "Boeing 737 MAX 8"};
        simulator.set(var::OnGround, 1);
        simulator.set(var::ParkingBrake, 1);
        simulator.set(var::TotalWeight, 70000);
        simulator.set(var::EmptyWeight, 45000);
        simulator.set(var::FuelQuantity, 9000);
        simulator.state.setText(var::AtcId, "EC-SIM");
    }

    void start(bool withPort = true) {
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        if (withPort) {
            session->attachFlightPlan(&port);
        }
        tick();
    }

    void tick(domain::TimeMs advanceMs = 100) {
        clock.now += advanceMs;
        session->tick();
    }

    void run(domain::TimeMs ms) {
        for (domain::TimeMs t = 0; t < ms; t += 100) {
            tick();
        }
    }

    bool dispatcherSpoke() const {
        return std::find(voices.played.begin(), voices.played.end(), "dispatcher:dispatcherLoadSheet") !=
               voices.played.end();
    }

    test::FakeSimulator simulator;
    test::FakeButtonInput buttons;
    test::FakeVoices voices;
    test::MemorySettings settings;
    test::FakeClock clock;
    test::FakeFlightPlanPort port;
    app::AircraftRegistry registry;
    std::unique_ptr<app::CrewSession> session;
};

}  // namespace

TEST_F(FlightPlanSessionTest, ThePlanIsFetchedWhenTheFlightStartsAndCompletesTheSheet) {
    port.autoAnswer = goodPlan();
    start();
    EXPECT_TRUE(port.usernames.empty());  // nothing before the flight
    session->startFlight();
    tick();
    EXPECT_EQ(port.usernames, (std::vector<std::string>{"pilot name"}));

    run(app::crew::DISPATCHER_AT_MS + 20000);
    ASSERT_TRUE(session->loadSheet().has_value());
    const auto& sheet = session->loadSheet()->sheet;
    EXPECT_EQ(sheet.tripFuel, 4200.0);
    EXPECT_EQ(sheet.law, 65800.0);
    EXPECT_EQ(sheet.registration, "EC-OFP");
    EXPECT_EQ(port.usernames.size(), 1u);  // no second fetch, the plan is there
}

TEST_F(FlightPlanSessionTest, WithoutUsernameNothingIsFetchedAndTheSheetKeepsItsBlanks) {
    settings.stored.simbriefUsername.clear();
    port.autoAnswer = goodPlan();
    start();
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS + 20000);
    EXPECT_TRUE(port.usernames.empty());
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_FALSE(session->loadSheet()->sheet.tripFuel);
    EXPECT_FALSE(session->loadSheet()->sheet.law);
    EXPECT_EQ(session->loadSheet()->sheet.registration, "EC-SIM");
}

TEST_F(FlightPlanSessionTest, WithoutASourceTheSheetIsBuiltAsBefore) {
    start(false);
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS + 20000);
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_FALSE(session->loadSheet()->sheet.tripFuel);
}

TEST_F(FlightPlanSessionTest, AStalePlanIsNotUsed) {
    port.autoAnswer = goodPlan(25 * 3600);
    start();
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS + 20000);
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_FALSE(session->loadSheet()->sheet.tripFuel);
    EXPECT_EQ(session->loadSheet()->sheet.registration, "EC-SIM");
    const auto& log = session->status().log;
    EXPECT_TRUE(std::any_of(log.begin(), log.end(), [](const app::LogEntry& e) {
        return e.text.find("flight plan not used") != std::string::npos;
    }));
}

TEST_F(FlightPlanSessionTest, APlanOfAnotherAircraftIsNotUsed) {
    port.autoAnswer = goodPlan(600, "A20N");
    start();
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS + 20000);
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_FALSE(session->loadSheet()->sheet.tripFuel);
}

TEST_F(FlightPlanSessionTest, TheDispatcherWaitsForAPendingFetchAndUsesItsAnswer) {
    start();
    session->startFlight();
    tick();
    ASSERT_EQ(port.pending.size(), 1u);  // never answered so far
    run(app::crew::DISPATCHER_AT_MS - 2000);
    EXPECT_FALSE(dispatcherSpoke());
    run(2500);
    // the dispatcher is about to come but the plan has not arrived: he waits
    EXPECT_FALSE(dispatcherSpoke());
    EXPECT_FALSE(session->loadSheet().has_value());

    port.answer(goodPlan());
    run(15000);
    EXPECT_TRUE(dispatcherSpoke());
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_EQ(session->loadSheet()->sheet.tripFuel, 4200.0);
}

TEST_F(FlightPlanSessionTest, TheSheetComesWithoutThePlanWhenTheFetchIsTooLate) {
    start();
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS + app::CrewSession::FLIGHT_PLAN_WAIT_MS - 1000);
    EXPECT_FALSE(dispatcherSpoke());  // still waiting
    run(3000);
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_FALSE(session->loadSheet()->sheet.tripFuel);
    EXPECT_EQ(session->loadSheet()->sheet.registration, "EC-SIM");
    EXPECT_TRUE(dispatcherSpoke());

    // the late answer changes nothing in the sheet already delivered
    port.answer(goodPlan());
    run(1000);
    EXPECT_FALSE(session->loadSheet()->sheet.tripFuel);
}

TEST_F(FlightPlanSessionTest, AFailedFetchIsRepeatedOnceWhenTheDispatcherIsAboutToCome) {
    port.autoAnswer = failure();
    start();
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS - 5000);
    EXPECT_EQ(port.usernames.size(), 1u);

    port.autoAnswer = goodPlan();
    run(10000);
    EXPECT_EQ(port.usernames.size(), 2u);
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_EQ(session->loadSheet()->sheet.tripFuel, 4200.0);

    // once only
    run(60000);
    EXPECT_EQ(port.usernames.size(), 2u);
}

TEST_F(FlightPlanSessionTest, AFailedFetchThatFailsAgainGivesTheSheetWithoutPlan) {
    port.autoAnswer = failure();
    start();
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS + 20000);
    EXPECT_EQ(port.usernames.size(), 2u);
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_FALSE(session->loadSheet()->sheet.tripFuel);
}
