// The orders of the captain for the autopilot panel through the voice path: heard, the first officer sets them and
// reads them back, checks the panel and corrects what the knobs missed.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/b38m/B38mModule.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/CrewSession.h"
#include "fakes/Fakes.h"
#include "fakes/VoiceFakes.h"

using namespace vc;

namespace {

class CrewSessionAutoflightTest : public ::testing::Test {
protected:
    explicit CrewSessionAutoflightTest(bool boeing = true) : boeing_(boeing) {}

    void SetUp() override {
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.operationMode = app::OperationMode::VoiceRecognition;
        settings.stored.softMuteButton = {app::ButtonBinding::Kind::Keyboard, "F9"};
        registry.add(std::make_unique<b38m::B38mModule>());
        registry.add(std::make_unique<a32x::A32xModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        session->attachVoiceRecognition(&recognizer, &softMute, &log);

        if (boeing_) {
            simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
            simulator.set(b38m::var::SpeedInMach, 0);
            simulator.set(b38m::var::SelectedAltitude, 3000);
            simulator.set(b38m::var::HeadingBug, 90);
        } else {
            simulator.identity = app::AircraftIdentity{"ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text", "FenixA320 CFM SL"};
            simulator.set(a32x::var::AircraftType, 3);
            simulator.set(a32x::var::FcuAltitude, 3000);
            simulator.set(a32x::var::FcuHeading, 90);
            simulator.set(a32x::var::FcuSpeed, 210);
            simulator.set(a32x::var::HeadingManaged, 0);
            simulator.set(a32x::var::SpeedManaged, 0);
            simulator.set(a32x::var::MachMode, 0);
        }
        simulator.set(b38m::var::OnGround, 0);
        tick();
        session->startFlight();
        tick();
        session->pressPrimary();  // unmute
        tickFor(20000);           // the greeting of the crew
        goTo(domain::FlightPhase::Cruise);
        voices.played.clear();
        simulator.executed.clear();
    }

    /** The phase of the flight, by the buttons of the captain: orders are only heard when the crew expects nothing */
    void goTo(domain::FlightPhase phase) {
        for (int i = 0; i < 20 && session->status().phase != phase; ++i) {
            const bool forward = static_cast<int>(session->status().phase) < static_cast<int>(phase);
            if (forward) {
                session->nextPhase();
            } else {
                session->previousPhase();
            }
            tickFor(500);
        }
        ASSERT_EQ(session->status().phase, phase);
        tickFor(10000);  // the crew finishes what the change of phase asks and the idle time passes
    }

    bool inGrammar(const std::string& phrase) const {
        const auto found = recognizer.grammars.find("en");
        return found != recognizer.grammars.end() &&
               std::find(found->second.begin(), found->second.end(), phrase) != found->second.end();
    }

    void tick(domain::TimeMs advanceMs = 100) {
        clock.now += advanceMs;
        session->tick();
    }

    void tickFor(domain::TimeMs ms) {
        for (domain::TimeMs t = 0; t < ms; t += 100) {
            tick();
        }
    }

    /** What the first officer said, without the voice name */
    std::string said() const {
        std::string text;
        for (const auto& phrase : voices.played) {
            text += (text.empty() ? "" : " ") + phrase.substr(phrase.find(':') + 1);
        }
        return text;
    }

    bool logged(const std::string& text) const {
        const auto& entries = session->status().log;
        return std::any_of(entries.begin(), entries.end(),
                           [&](const app::LogEntry& entry) { return entry.text.find(text) != std::string::npos; });
    }

    bool executedName(const std::string& name) const {
        return std::any_of(simulator.executed.begin(), simulator.executed.end(),
                           [&](const domain::CockpitAction& action) { return action.name == name; });
    }

    bool boeing_;
    test::FakeSimulator simulator;
    test::FakeButtonInput buttons;
    test::FakeVoices voices;
    test::MemorySettings settings;
    test::FakeClock clock;
    test::FakeSpeechRecognizer recognizer;
    test::FakeHoldObserver softMute;
    test::FakeDiagnosticLog log;
    app::AircraftRegistry registry;
    std::unique_ptr<app::CrewSession> session;
};

class CrewSessionAutoflightFenixTest : public CrewSessionAutoflightTest {
protected:
    CrewSessionAutoflightFenixTest() : CrewSessionAutoflightTest(false) {}
};

}  // namespace

TEST_F(CrewSessionAutoflightTest, TheOrdersAreInTheGrammarOfTheVoice) {
    const auto& grammar = recognizer.grammars.at("en");
    EXPECT_TRUE(std::find(grammar.begin(), grammar.end(), "heading two seven zero") != grammar.end());
    EXPECT_TRUE(std::find(grammar.begin(), grammar.end(), "level change") != grammar.end());
}

TEST_F(CrewSessionAutoflightTest, AHeadingOrderSetsTheBugAndIsReadBack) {
    recognizer.hear("heading two seven zero");
    tickFor(15000);
    EXPECT_TRUE(executedName("HEADING_BUG_SET"));
    EXPECT_EQ(said(), "afHeading numTwo numSeven numZero afSet");
    EXPECT_TRUE(log.contains("accepted, autopilot order"));
}

TEST_F(CrewSessionAutoflightTest, AnOrderTheAircraftCannotDoIsLoggedAndNothingIsSaid) {
    recognizer.hear("open climb");
    tickFor(10000);
    EXPECT_TRUE(voices.played.empty());
    EXPECT_TRUE(std::none_of(simulator.executed.begin(), simulator.executed.end(), [](const domain::CockpitAction& action) {
        return action.name.starts_with("FCC_") || action.name == "HEADING_BUG_SET";
    }));
    EXPECT_TRUE(logged("Autopilot order not done"));
}

TEST_F(CrewSessionAutoflightTest, TheFirstOfficerCorrectsAKnobThatMissedTheValue) {
    recognizer.hear("altitude five thousand");
    tickFor(10000);
    const auto first = std::count_if(simulator.executed.begin(), simulator.executed.end(), [](const auto& action) {
        return action.name == "FCC_ALTITUDE_SEL";
    });
    EXPECT_GE(first, 2);  // the order and at least one correction (the fake simulator does not move the selector)
    EXPECT_LE(first, 3);  // and never more than two corrections
}

TEST_F(CrewSessionAutoflightTest, WhenThePanelShowsTheValueThereIsNoCorrection) {
    recognizer.hear("altitude five thousand");
    tickFor(2000);
    simulator.set(b38m::var::SelectedAltitude, 5000);  // the aircraft took it
    tickFor(10000);
    const auto count = std::count_if(simulator.executed.begin(), simulator.executed.end(), [](const auto& action) {
        return action.name == "FCC_ALTITUDE_SEL";
    });
    EXPECT_EQ(count, 1);
}

TEST_F(CrewSessionAutoflightFenixTest, AHeadingOrderTurnsTheEncoderAndPullsTheKnob) {
    recognizer.hear("heading one eight zero");
    tickFor(15000);
    double steps = 0;
    double pulls = 0;
    for (const auto& action : simulator.executed) {
        steps += action.name == a32x::var::EncoderHeading ? action.value : 0.0;
        pulls += action.name == a32x::var::KnobHeading ? action.value : 0.0;
    }
    // the fake simulator does not turn the window: the order and the corrections (two at most) are 90 counts each, and
    // the knob is pulled once, by the order
    EXPECT_GE(steps, 90.0);
    EXPECT_LE(steps, 270.0);
    EXPECT_NEAR(std::fmod(steps, 90.0), 0.0, 1e-9);
    EXPECT_NEAR(pulls, 1.0, 1e-9);
    EXPECT_EQ(said().substr(0, said().find(" afSet") + 6), "afHeading numOne numEight numZero afSet");
}

// --- when the orders are listened for: only when nothing else is expected --------------------------------------------

TEST_F(CrewSessionAutoflightTest, TheOrdersAreListenedForInCruiseWhenTheCrewExpectsNothing) {
    EXPECT_TRUE(inGrammar("heading two seven zero"));
    EXPECT_TRUE(inGrammar("level change"));
}

TEST_F(CrewSessionAutoflightTest, TheOrdersAreNeverListenedForOnTheTakeoffRollTheLandingOrTheGoAround) {
    using domain::FlightPhase;
    for (const auto phase : {FlightPhase::Idle, FlightPhase::Takeoff, FlightPhase::Landing, FlightPhase::GoAround}) {
        EXPECT_FALSE(app::CrewSession::autoflightPhaseAllowed(phase)) << domain::toString(phase);
    }
    for (const auto phase : {FlightPhase::Preflight, FlightPhase::Taxi, FlightPhase::AfterTakeoff, FlightPhase::Climb,
                             FlightPhase::Cruise, FlightPhase::DescentPreparation, FlightPhase::Descent,
                             FlightPhase::Approach, FlightPhase::AfterLanding}) {
        EXPECT_TRUE(app::CrewSession::autoflightPhaseAllowed(phase)) << domain::toString(phase);
    }
}

TEST_F(CrewSessionAutoflightTest, TheOrdersAreNotListenedForOnTheTakeoffRoll) {
    simulator.set(b38m::var::OnGround, 1);  // rolling: the aircraft does not leave the phase by itself
    goTo(domain::FlightPhase::Takeoff);
    EXPECT_FALSE(inGrammar("heading two seven zero"));
    EXPECT_FALSE(inGrammar("level change"));
}

TEST_F(CrewSessionAutoflightTest, TheOrdersAreNotListenedForWhileAFlowOrAChecklistRuns) {
    simulator.set(b38m::var::OnGround, 1);
    goTo(domain::FlightPhase::Preflight);  // the cockpit preparation: flows and the preflight checklists
    EXPECT_FALSE(inGrammar("heading two seven zero"));
}

TEST_F(CrewSessionAutoflightTest, TheOrdersWaitForTheCrewToBeIdleAMomentBeforeTheyAreOffered) {
    simulator.set(b38m::var::OnGround, 1);
    goTo(domain::FlightPhase::Takeoff);
    ASSERT_FALSE(inGrammar("heading two seven zero"));
    simulator.set(b38m::var::OnGround, 0);
    session->nextPhase();  // after takeoff
    tick();
    tick();
    EXPECT_FALSE(inGrammar("heading two seven zero")) << "not at once: the callouts of the lift off";
    goTo(domain::FlightPhase::Cruise);
    EXPECT_TRUE(inGrammar("heading two seven zero")) << "when the crew is idle again";
}

TEST_F(CrewSessionAutoflightTest, AnOrderSaidWhenTheOrdersAreNotListenedForIsNotDone) {
    simulator.set(b38m::var::OnGround, 1);
    goTo(domain::FlightPhase::Takeoff);
    simulator.executed.clear();
    recognizer.hear("heading two seven zero");
    tickFor(15000);
    EXPECT_FALSE(executedName("HEADING_BUG_SET"));
    EXPECT_FALSE(logged("Autopilot order: heading"));
}

TEST_F(CrewSessionAutoflightTest, AnOrderIsNotTakenForTheResponseToAChecklistItem) {
    // a checklist is being read: the words of the orders are not in the grammar, "heading two seven zero" is unknown
    simulator.set(b38m::var::OnGround, 1);
    goTo(domain::FlightPhase::Preflight);
    recognizer.hear("heading two seven zero");
    tickFor(5000);
    EXPECT_FALSE(logged("Autopilot order: heading"));
    EXPECT_FALSE(executedName("HEADING_BUG_SET"));
}

// --- never on the ground; open from the gear up after takeoff --------------------------------------------------------

TEST_F(CrewSessionAutoflightTest, TheOrdersAreNeverListenedForOnTheGroundWhateverThePhase) {
    simulator.set(b38m::var::OnGround, 1);
    for (const auto phase : {domain::FlightPhase::Taxi, domain::FlightPhase::BeforeTakeoff, domain::FlightPhase::AfterLanding}) {
        goTo(phase);
        EXPECT_FALSE(inGrammar("heading two seven zero")) << domain::toString(phase);
        EXPECT_FALSE(inGrammar("level change")) << domain::toString(phase);
    }
}

TEST_F(CrewSessionAutoflightTest, VerticalSpeedSaidOnTheGroundIsNotAnOrder) {
    simulator.set(b38m::var::OnGround, 1);
    goTo(domain::FlightPhase::Taxi);
    simulator.executed.clear();
    recognizer.hear("vertical speed");
    recognizer.hear("v s");
    tickFor(10000);
    EXPECT_FALSE(logged("Autopilot order:"));
    EXPECT_TRUE(std::none_of(simulator.executed.begin(), simulator.executed.end(), [](const domain::CockpitAction& action) {
        return action.name.starts_with("FCC_");
    }));
}

TEST_F(CrewSessionAutoflightTest, TheOrdersOpenAtOnceWhenTheGearIsSelectedUpAfterTakeoffWhileTheCrewIsBusy) {
    simulator.set(b38m::var::OnGround, 1);
    goTo(domain::FlightPhase::Takeoff);
    simulator.set(b38m::var::OnGround, 0);
    simulator.set(b38m::var::GearHandleDown, 1);
    session->nextPhase();  // after takeoff: gear up flow, flaps, ...
    tickFor(500);
    EXPECT_FALSE(inGrammar("heading two seven zero")) << "gear still down";
    simulator.set(b38m::var::GearHandleDown, 0);
    tickFor(300);
    EXPECT_TRUE(inGrammar("heading two seven zero")) << "gear selected up: no waiting for the flows";
    simulator.executed.clear();
    recognizer.hear("heading two seven zero");
    tickFor(3000);
    EXPECT_TRUE(executedName("HEADING_BUG_SET"));
}

TEST_F(CrewSessionAutoflightTest, TheOrdersOpenWithTheGearUpOnTheTakeoffPhaseOnlyWhenAirborne) {
    simulator.set(b38m::var::OnGround, 1);
    simulator.set(b38m::var::GearHandleDown, 0);  // a gear lever up on the ground is not the window
    goTo(domain::FlightPhase::Takeoff);
    EXPECT_FALSE(inGrammar("heading two seven zero"));
}

TEST_F(CrewSessionAutoflightFenixTest, TheOrdersOpenAtOnceWhenTheGearIsSelectedUpAfterTakeoff) {
    simulator.set(b38m::var::OnGround, 1);
    simulator.set(a32x::var::GearLever, 1);
    goTo(domain::FlightPhase::Takeoff);
    simulator.set(b38m::var::OnGround, 0);
    session->nextPhase();
    tickFor(500);
    EXPECT_FALSE(inGrammar("heading two seven zero"));
    simulator.set(a32x::var::GearLever, 0);
    tickFor(300);
    EXPECT_TRUE(inGrammar("heading two seven zero"));
}

TEST_F(CrewSessionAutoflightFenixTest, TheOrdersAreNeverListenedForOnTheGroundAtTheStartOfTheTaxi) {
    simulator.set(b38m::var::OnGround, 1);
    goTo(domain::FlightPhase::Taxi);
    EXPECT_FALSE(inGrammar("heading two seven zero"));
    simulator.executed.clear();
    recognizer.hear("v s");
    tickFor(5000);
    EXPECT_FALSE(logged("Autopilot order:"));
}
