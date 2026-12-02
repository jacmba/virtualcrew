#include <gtest/gtest.h>

#include "aircraft/b38m/B38mModule.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/CrewSession.h"
#include "fakes/Fakes.h"

using namespace vc;
namespace var = vc::b38m::var;

namespace {

class CrewSessionTest : public ::testing::Test {
protected:
    CrewSessionTest() {
        registry.add(std::make_unique<b38m::B38mModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
    }

    void tick(domain::TimeMs advanceMs = 100) {
        clock.now += advanceMs;
        session->tick();
    }

    test::FakeSimulator simulator;
    test::FakeButtonInput buttons;
    test::FakeVoices voices;
    test::MemorySettings settings;
    test::FakeClock clock;
    app::AircraftRegistry registry;
    std::unique_ptr<app::CrewSession> session;
};

}  // namespace

TEST_F(CrewSessionTest, UnsupportedAircraftKeepsTheCrewInactive) {
    simulator.identity = app::AircraftIdentity{"A20N", "AIRBUS", "Airbus A320neo"};
    tick();

    EXPECT_TRUE(session->status().moduleId.empty());
    EXPECT_TRUE(simulator.subscriptions.empty());
}

TEST_F(CrewSessionTest, The737MaxActivatesItsModuleAndSubscribesItsVariables) {
    simulator.identity = app::AircraftIdentity{"TT:ATCCOM.AC_MODEL_B38M.0.text", "BOEING", "Boeing 737 MAX 8"};
    tick();

    EXPECT_EQ(session->status().moduleId, "b38m");
    EXPECT_FALSE(simulator.subscriptions.empty());
}

TEST_F(CrewSessionTest, MissingInputEventsAreLoggedOnceWhenTheEnumerationIsAvailable) {
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    tick();
    const auto countLines = [&](const std::string& text) {
        int n = 0;
        for (const auto& entry : session->status().log) {
            n += entry.text.find(text) != std::string::npos ? 1 : 0;
        }
        return n;
    };
    EXPECT_EQ(countLines("Input events"), 0);  // not enumerated yet

    simulator.inputEvents = std::vector<std::string>{};  // an aircraft without any input event
    tick();
    tick();
    EXPECT_EQ(countLines("Input events not found in the aircraft: "), 1);
    const auto missing = session->missingInputEvents();
    ASSERT_TRUE(missing.has_value());
    EXPECT_FALSE(missing->empty());
}

TEST_F(CrewSessionTest, AllTheInputEventsFoundIsLogged) {
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    std::vector<std::string> all;
    for (const auto& spec : b38m::B38mModule().variables()) {
        if (spec.name.starts_with("B:")) {
            all.push_back(spec.name.substr(2));
        }
    }
    simulator.inputEvents = all;
    tick();
    tick();
    bool found = false;
    for (const auto& entry : session->status().log) {
        found = found || entry.text == "All the input events of the aircraft were found";
    }
    EXPECT_TRUE(found);
}

TEST_F(CrewSessionTest, ChecklistIsRequestedAndReadWithTheVoiceOfEachSeat) {
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    simulator.set(var::OnGround, 1);
    simulator.set(var::ParkingBrake, 0);
    simulator.set(var::GroundSpeed, 10);
    simulator.set(var::Engine1Combustion, 1);
    simulator.set(var::Engine2Combustion, 1);
    simulator.set(var::Engine1N2, 60);
    simulator.set(var::Engine2N2, 60);
    tick();

    session->startFlight();
    tick();
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Taxi);
    EXPECT_EQ(session->status().nextAction, "BEFORE TAXI checklist");

    session->pressPrimary();
    tick();
    tick(2000);

    // the user (captain, PF) has the male voice, the virtual first officer (PM) the female voice
    EXPECT_EQ(voices.played, (std::vector<std::string>{"male:beforeTaxiChecklist", "female:clGenerators"}));
    EXPECT_EQ(session->status().checklistName, "BEFORE TAXI");
}

TEST_F(CrewSessionTest, PreflightCountdownIsShownAndCanBeAccelerated) {
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    simulator.set(var::OnGround, 1);
    simulator.set(var::ParkingBrake, 1);
    tick();
    session->startFlight();
    tick();

    EXPECT_EQ(session->status().phase, domain::FlightPhase::Preflight);
    EXPECT_EQ(session->status().preflightDurationS, 30 * 60);
    // the first officer starts with the preliminary preflight: no acceleration while busy
    EXPECT_EQ(session->status().flowName, "Preliminary preflight");
    for (int i = 0; i < 90; ++i) {
        tick(1000);
    }
    EXPECT_TRUE(session->status().flowName.empty());
    const int remaining = session->status().preflightRemainingS;

    session->togglePreflightAcceleration();
    tick();
    EXPECT_TRUE(session->status().preflightAccelerated);
    tick(1000);
    EXPECT_LE(session->status().preflightRemainingS, remaining - 25);
}

TEST_F(CrewSessionTest, SettingsAreSavedAndButtonsRebound) {
    auto updated = session->settings();
    updated.primaryButton = app::ButtonBinding{app::ButtonBinding::Kind::LocalVariable, "L:VCREW_PRIMARY"};
    session->updateSettings(updated);
    tick();

    EXPECT_EQ(settings.saves, 1);
    EXPECT_EQ(simulator.primaryBinding.value, "L:VCREW_PRIMARY");
}

TEST_F(CrewSessionTest, SimulatorButtonRequestsArePressed) {
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    simulator.set(var::OnGround, 1);
    simulator.set(var::GroundSpeed, 10);
    simulator.set(var::Engine1Combustion, 1);
    simulator.set(var::Engine2Combustion, 1);
    tick();
    session->startFlight();
    tick();

    simulator.requests.push_back(app::SimulatorRequest::PrimaryButton);
    tick();
    EXPECT_EQ(session->status().checklistName, "BEFORE TAXI");
}

TEST_F(CrewSessionTest, ButtonInputRequestsPressThePrimaryButton) {
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    simulator.set(var::OnGround, 1);
    simulator.set(var::GroundSpeed, 10);
    simulator.set(var::Engine1Combustion, 1);
    simulator.set(var::Engine2Combustion, 1);
    tick();
    session->startFlight();
    tick();

    buttons.requests.push_back(app::SimulatorRequest::PrimaryButton);
    tick();
    EXPECT_EQ(session->status().checklistName, "BEFORE TAXI");
}

TEST_F(CrewSessionTest, ButtonInputIsBoundWithTheSettings) {
    tick();  // the first tick connects the simulator, which rebinds
    const int before = buttons.binds;
    EXPECT_GE(before, 1);
    auto updated = session->settings();
    updated.secondaryButton = app::ButtonBinding{app::ButtonBinding::Kind::Keyboard, "Ctrl+Shift+F2"};
    session->updateSettings(updated);
    tick();

    EXPECT_EQ(buttons.binds, before + 1);
    EXPECT_EQ(buttons.secondaryBinding.value, "Ctrl+Shift+F2");
}

namespace {
std::vector<double> focusWrites(const test::FakeSimulator& simulator) {
    std::vector<double> values;
    for (const auto& action : simulator.executed) {
        if (action.kind == domain::CockpitAction::Kind::SetVariable && action.name == "L:VCREW_INPUT_FOCUS") {
            values.push_back(action.value);
        }
    }
    return values;
}
}  // namespace

TEST_F(CrewSessionTest, InputFocusIsWrittenToTheLocalVariable) {
    tick();
    simulator.executed.clear();

    session->setInputFocus(true, false);
    tick();
    session->setInputFocus(true, true);
    tick();
    session->setInputFocus(false, false);
    tick();

    EXPECT_EQ(focusWrites(simulator), (std::vector<double>{1, 2, 0}));
}

TEST_F(CrewSessionTest, InputFocusFallsBackToNoneWithoutUpdates) {
    tick();
    session->setInputFocus(true, true);
    tick();
    simulator.executed.clear();

    tick(59000);
    EXPECT_TRUE(focusWrites(simulator).empty());
    tick(1000);
    EXPECT_EQ(focusWrites(simulator), (std::vector<double>{0}));
    tick(1000);
    EXPECT_EQ(focusWrites(simulator).size(), 1u);
}

TEST_F(CrewSessionTest, InputFocusIsRefreshedByNewUpdates) {
    tick();
    session->setInputFocus(true, false);
    tick();
    tick(50000);
    session->setInputFocus(true, false);
    tick();
    simulator.executed.clear();

    tick(50000);
    EXPECT_TRUE(focusWrites(simulator).empty());
}

TEST_F(CrewSessionTest, InputFocusIsResetWithTheFlightAndOnDisconnect) {
    tick();
    session->setInputFocus(true, false);
    tick();
    simulator.executed.clear();
    session->resetFlight();
    tick();
    EXPECT_EQ(focusWrites(simulator), (std::vector<double>{0}));

    session->setInputFocus(true, false);
    tick();
    simulator.executed.clear();
    simulator.connection = app::ConnectionState::Disconnected;
    tick();
    tick(61000);
    EXPECT_TRUE(focusWrites(simulator).empty());
    simulator.connection = app::ConnectionState::Connected;
    tick();
    EXPECT_EQ(focusWrites(simulator), (std::vector<double>{0}));
}

namespace {

class QuitObserver final : public app::WindowRequestObserver {
public:
    void showWindowRequested() override {}
    void quitRequested() override { ++quits; }
    int quits = 0;
};

}  // namespace

TEST_F(CrewSessionTest, TheApplicationClosesWithTheSimulatorIfSet) {
    QuitObserver observer;
    session->setWindowRequestObserver(&observer);
    simulator.requests.push_back(app::SimulatorRequest::SimulatorQuit);
    tick();
    EXPECT_EQ(observer.quits, 1);

    auto updated = session->settings();
    updated.closeWithSimulator = false;
    session->updateSettings(updated);
    tick();
    simulator.requests.push_back(app::SimulatorRequest::SimulatorQuit);
    tick();
    EXPECT_EQ(observer.quits, 1);
    session->setWindowRequestObserver(nullptr);
}
