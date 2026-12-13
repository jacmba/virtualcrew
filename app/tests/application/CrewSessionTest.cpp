#include <gtest/gtest.h>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/b38m/B38mModule.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/crew/DispatcherMonitor.h"
#include "application/CrewSession.h"
#include "fakes/Fakes.h"

#include <algorithm>

using namespace vc;
namespace var = vc::b38m::var;

namespace {

class CrewSessionTest : public ::testing::Test {
protected:
    CrewSessionTest() {
        settings.stored.cabinCrew = false;  // the cabin crew has its own tests
        settings.stored.dispatcher = false; // and so has the dispatcher
        registry.add(std::make_unique<b38m::B38mModule>());
        registry.add(std::make_unique<a32x::A32xModule>());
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

TEST_F(CrewSessionTest, SwitchingToTheFenixActivatesItsCrewWithTheThirtyMinuteCountdown) {
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    tick();
    session->startFlight();
    tick();
    EXPECT_EQ(session->status().moduleId, "b38m");
    EXPECT_EQ(session->status().preflightDurationS, 30 * 60);

    // the testbench aircraft selector: another aircraft while the session runs
    simulator.identity = app::AircraftIdentity{"ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text",
                                               "FenixA320 CFM SL"};
    tick();
    EXPECT_EQ(session->status().moduleId, "a32x");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Idle);
    session->startFlight();
    tick();
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Preflight);
    EXPECT_EQ(session->status().preflightDurationS, 30 * 60);
    EXPECT_LE(session->status().preflightRemainingS, 30 * 60);
    EXPECT_GT(session->status().preflightRemainingS, 29 * 60);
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

TEST_F(CrewSessionTest, VoiceLanguageIsAppliedAtStartAndWhenChanged) {
    EXPECT_EQ(voices.language, "en");  // the default of the settings, set by the constructor

    auto updated = session->settings();
    updated.voiceLanguage = "de";
    session->updateSettings(updated);
    tick();

    EXPECT_EQ(voices.language, "de");
    EXPECT_EQ(settings.stored.voiceLanguage, "de");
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

TEST_F(CrewSessionTest, CabinCrewSettingsAreAppliedToTheVoicesAndTheSop) {
    settings.stored.cabinVolume = 0.4;
    settings.stored.cabinCrew = true;
    app::CrewSession other(simulator, voices, settings, clock, registry, &buttons);
    EXPECT_DOUBLE_EQ(voices.cabinVolume, 0.4);

    app::Settings changed = settings.stored;
    changed.cabinVolume = 0.25;
    changed.cabinCrew = false;
    other.updateSettings(changed);
    other.tick();
    EXPECT_DOUBLE_EQ(voices.cabinVolume, 0.25);
    EXPECT_FALSE(settings.stored.cabinCrew);
}

TEST_F(CrewSessionTest, CabinChannelDoesNotBlockTheFlowsAndIsLoggedWithItsSpeaker) {
    settings.stored.cabinCrew = true;
    app::CrewSession local(simulator, voices, settings, clock, registry, &buttons);
    voices.durations["attendantBoardingWelcome"] = 600000;  // ten minutes of PA
    simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
    simulator.set(var::OnGround, 1);
    simulator.set(var::ParkingBrake, 1);
    const auto step = [&](domain::TimeMs ms) {
        for (domain::TimeMs t = 0; t < ms; t += 100) {
            clock.now += 100;
            local.tick();
        }
    };
    step(200);
    local.startFlight();
    step(21 * 60 * 1000);  // 21 minutes of preflight

    const auto speech = [&] {
        std::vector<std::string> log;
        for (const auto& entry : local.status().log) {
            if (entry.kind == app::LogEntry::Kind::Speech) {
                log.push_back(entry.text);
            }
        }
        return log;
    };
    const auto has = [](const std::vector<std::string>& log, const std::string& text) {
        return std::any_of(log.begin(), log.end(), [&](const std::string& line) { return line.starts_with(text); });
    };
    // the interphone dialogue of minute 5 and the PA of minute 20 are in the log with their speaker
    EXPECT_TRUE(has(speech(), "FX: [doorKnock]"));
    EXPECT_TRUE(has(speech(), "FA: "));
    EXPECT_TRUE(has(speech(), "CAPT: "));
    EXPECT_TRUE(has(speech(), "FX: [paChime]"));
    EXPECT_TRUE(has(speech(), "PA: "));
    ASSERT_FALSE(voices.playedCabin.empty());
    EXPECT_EQ(voices.playedCabin.back(), "attendant-female:attendantBoardingWelcome");

    // the PA lasts ten minutes, the pedestal flow of minute 24 and the doors interphone call of the last minute go on
    step(8 * 60 * 1000 + 20 * 1000);  // T+29:20, the welcome PA still playing
    const auto flowStarted = std::any_of(local.status().log.begin(), local.status().log.end(), [](const auto& entry) {
        return entry.text == "Flow: First officer preflight: pedestal";
    });
    EXPECT_TRUE(flowStarted);
    EXPECT_TRUE(has(speech(), "FA: attendantDoorsArmed"));
    // ... but the PA about the doors waits for the welcome in the cabin queue
    EXPECT_EQ(voices.playedCabin.back(), "attendant-female:attendantBoardingWelcome");
}

// --- Dispatcher and load sheet ---------------------------------------------------------------------------------------

namespace {

std::vector<double> loadSheetRequests(const test::FakeSimulator& simulator) {
    std::vector<double> values;
    for (const auto& action : simulator.executed) {
        if (action.kind == domain::CockpitAction::Kind::SetVariable && action.name == "L:VCREW_LOADSHEET_REQ") {
            values.push_back(action.value);
        }
    }
    return values;
}

bool played(const test::FakeVoices& voices, const std::string& entry) {
    return std::find(voices.played.begin(), voices.played.end(), entry) != voices.played.end();
}

class DispatcherSessionTest : public CrewSessionTest {
protected:
    DispatcherSessionTest() {
        settings.stored.dispatcher = true;
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
        simulator.set(var::OnGround, 1);
        simulator.set(var::ParkingBrake, 1);
        simulator.set(var::TotalWeight, 70000);
        simulator.set(var::EmptyWeight, 45000);
        simulator.set(var::FuelQuantity, 9000);
        simulator.state.setText(var::AtcId, "EC-ABC");
        tick();
    }

    void run(domain::TimeMs ms) {
        for (domain::TimeMs t = 0; t < ms; t += 100) {
            tick();
        }
    }

    /** Starts the flight and runs until the dispatcher has spoken */
    void untilTheSheetIsDelivered() {
        session->startFlight();
        run(app::crew::DISPATCHER_AT_MS + 20000);
    }
};

}  // namespace

TEST_F(DispatcherSessionTest, TheSheetIsDeliveredAndTheWindowOpensWhenTheDispatcherStartsToSpeak) {
    session->startFlight();
    run(app::crew::DISPATCHER_AT_MS - 10000);
    EXPECT_FALSE(session->status().loadSheetAvailable);
    EXPECT_FALSE(session->loadSheet().has_value());
    EXPECT_TRUE(loadSheetRequests(simulator).empty());

    run(20000);
    EXPECT_TRUE(played(voices, "dispatcher:dispatcherLoadSheet"));
    ASSERT_TRUE(session->loadSheet().has_value());
    EXPECT_TRUE(session->status().loadSheetAvailable);
    EXPECT_FALSE(session->status().loadSheetSigned);
    EXPECT_EQ(session->loadSheet()->sheet.registration, "EC-ABC");
    EXPECT_EQ(session->loadSheet()->sheet.tow, 70000.0);
    EXPECT_EQ(loadSheetRequests(simulator), (std::vector<double>{1}));
    // the knock comes first on the effects channel
    EXPECT_EQ(voices.played.size() > 2, true);
    const auto dispatcherAt = std::find(voices.played.begin(), voices.played.end(), "dispatcher:dispatcherLoadSheet");
    ASSERT_NE(dispatcherAt, voices.played.begin());
    EXPECT_EQ(*(dispatcherAt - 1), "effects:doorKnock");
}

TEST_F(DispatcherSessionTest, SigningThanksTheCaptainFiveSecondsLaterAndHeAnswers) {
    untilTheSheetIsDelivered();
    session->signLoadSheet("  Jane   Doe ");
    tick();
    ASSERT_TRUE(session->loadSheet()->signedByCaptain);
    EXPECT_EQ(session->loadSheet()->captain, "Jane   Doe");  // trimmed
    EXPECT_TRUE(session->status().loadSheetSigned);

    run(domain::LOAD_SHEET_THANKS_DELAY_MS - 500);
    EXPECT_FALSE(played(voices, "dispatcher:dispatcherThanks"));
    run(2000);
    EXPECT_TRUE(played(voices, "dispatcher:dispatcherThanks"));
    run(3000);
    EXPECT_TRUE(played(voices, "male:thanksSeeYou"));  // the captain's voice
    // once, also if signed again
    session->signLoadSheet("Someone else");
    run(10000);
    EXPECT_EQ(std::count(voices.played.begin(), voices.played.end(), "dispatcher:dispatcherThanks"), 1);
    EXPECT_EQ(session->loadSheet()->captain, "Jane   Doe");
}

TEST_F(DispatcherSessionTest, AnEmptyNameDoesNotSignAndALongOneIsCut) {
    untilTheSheetIsDelivered();
    session->signLoadSheet("   ");
    tick();
    EXPECT_FALSE(session->loadSheet()->signedByCaptain);
    session->signLoadSheet(std::string(100, 'x'));
    tick();
    EXPECT_TRUE(session->loadSheet()->signedByCaptain);
    EXPECT_EQ(session->loadSheet()->captain.size(), app::CrewSession::MAX_CAPTAIN_NAME);
}

TEST_F(DispatcherSessionTest, NothingBreaksWhenTheSheetIsNeverSigned) {
    untilTheSheetIsDelivered();
    run(10 * 60 * 1000);
    EXPECT_TRUE(session->status().loadSheetAvailable);
    EXPECT_FALSE(session->status().loadSheetSigned);
    EXPECT_FALSE(played(voices, "dispatcher:dispatcherThanks"));
    // the preflight went on: the first officer did his flows
    EXPECT_FALSE(session->status().flowName.empty() && session->status().phase == domain::FlightPhase::Idle);
}

TEST_F(DispatcherSessionTest, SigningWithoutASheetIsIgnored) {
    session->startFlight();
    run(1000);
    session->signLoadSheet("Jane Doe");
    run(1000);
    EXPECT_FALSE(session->loadSheet().has_value());
    EXPECT_FALSE(session->status().loadSheetSigned);
}

TEST_F(DispatcherSessionTest, TheWindowCanBeOpenedAgainAndTheRequestIsClearedAfterAMinute) {
    untilTheSheetIsDelivered();
    session->signLoadSheet("Jane Doe");
    run(500);
    session->openLoadSheet();
    run(200);
    const auto requests = loadSheetRequests(simulator);
    ASSERT_GE(requests.size(), 2u);
    EXPECT_EQ(requests.front(), 1.0);
    EXPECT_NE(requests[requests.size() - 1], requests[requests.size() - 2]);  // a new value: the viewers see a change
    run(app::CrewSession::LOAD_SHEET_REQUEST_TIMEOUT_MS + 1000);
    EXPECT_EQ(loadSheetRequests(simulator).back(), 0.0);
    // the crew copy stays available
    EXPECT_TRUE(session->status().loadSheetAvailable);
}

TEST_F(DispatcherSessionTest, OpeningWithoutASheetDoesNothing) {
    session->openLoadSheet();
    run(500);
    EXPECT_TRUE(loadSheetRequests(simulator).empty());
}

TEST_F(DispatcherSessionTest, ANewFlightForgetsTheSheetAndClosesTheRequest) {
    untilTheSheetIsDelivered();
    session->signLoadSheet("Jane Doe");
    run(500);
    ASSERT_TRUE(session->loadSheet().has_value());
    session->resetFlight();
    run(300);
    EXPECT_FALSE(session->loadSheet().has_value());
    EXPECT_FALSE(session->status().loadSheetAvailable);
    EXPECT_FALSE(session->status().loadSheetSigned);
    EXPECT_EQ(loadSheetRequests(simulator).back(), 0.0);

    // and the dispatcher comes again in the next flight
    voices.played.clear();
    untilTheSheetIsDelivered();
    EXPECT_TRUE(played(voices, "dispatcher:dispatcherLoadSheet"));
    EXPECT_TRUE(session->loadSheet().has_value());
    EXPECT_FALSE(session->loadSheet()->signedByCaptain);
}

TEST_F(DispatcherSessionTest, SettingOffMeansNoDispatcherAndNoSheet) {
    app::Settings changed = settings.stored;
    changed.dispatcher = false;
    session->updateSettings(changed);
    untilTheSheetIsDelivered();
    EXPECT_FALSE(played(voices, "dispatcher:dispatcherLoadSheet"));
    EXPECT_FALSE(session->loadSheet().has_value());
    EXPECT_TRUE(loadSheetRequests(simulator).empty());
}

TEST_F(DispatcherSessionTest, TheDispatcherIsLoggedWithHisTag) {
    untilTheSheetIsDelivered();
    bool found = false;
    for (const auto& entry : session->status().log) {
        found = found || entry.text.starts_with("DI: ");
    }
    EXPECT_TRUE(found);
}
