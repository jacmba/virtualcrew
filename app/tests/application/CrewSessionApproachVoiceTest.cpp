// The commands of the approach the captain gives by voice without the crew offering them: "go around, flaps" with the gear
// down, "continue" at the minimums ("sigo" in Spanish), the gear down at any time. Heard, the first officer does and answers.

#include <gtest/gtest.h>

#include <algorithm>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/b38m/B38mModule.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/CrewSession.h"
#include "fakes/Fakes.h"
#include "fakes/VoiceFakes.h"

using namespace vc;

namespace {

bool contains(const std::vector<std::string>& list, const std::string& item) {
    return std::find(list.begin(), list.end(), item) != list.end();
}

class CrewSessionApproachVoiceTest : public ::testing::Test {
protected:
    /** `boeing`: the 737, otherwise the A320; `language`: the voice language of the settings */
    void start(bool boeing, const std::string& language = "en") {
        boeing_ = boeing;
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.operationMode = app::OperationMode::VoiceRecognition;
        settings.stored.voiceLanguage = language;
        settings.stored.softMuteButton = {app::ButtonBinding::Kind::Keyboard, "F9"};
        if (language == "es") {
            voices.texts = {{"goAroundFlapsFifteen", "Motor y al aire, flaps quince."},
                            {"goAroundFlaps", "Motor y al aire, flaps."},
                            {"minimumsContinue", "A la vista, sigo."},
                            {"gearDown", "Tren abajo."}};
        } else {
            voices.texts = {{"goAroundFlapsFifteen", "Go around, flaps fifteen."},
                            {"goAroundFlaps", "Go around, flaps."},
                            {"minimumsContinue", "Continue."},
                            {"gearDown", "Gear down."}};
        }
        registry.add(std::make_unique<b38m::B38mModule>());
        registry.add(std::make_unique<a32x::A32xModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        session->attachVoiceRecognition(&recognizer, &softMute, &log);
        if (boeing) {
            simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
        } else {
            simulator.identity =
                app::AircraftIdentity{"ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text", "FenixA320 CFM SL"};
            simulator.set(a32x::var::AircraftType, 3);
        }
        simulator.set(b38m::var::OnGround, 0);
        simulator.set(a32x::var::OnGround, 0);
        tick();
        session->startFlight();
        tick();
        session->pressPrimary();  // unmute
        tickFor(20000);
    }

    /** On the approach in the air: radio altitude, gear, flaps (index of the 737, lever position of the A320), speed */
    void approach(double radioAltitude, bool gearDown, int flaps, double ias) {
        simulator.set(b38m::var::OnGround, 0);
        simulator.set(a32x::var::OnGround, 0);
        simulator.set(boeing_ ? b38m::var::RadioAltitude : a32x::var::RadioAltitude, radioAltitude);
        simulator.set(boeing_ ? b38m::var::IndicatedAltitude : a32x::var::IndicatedAltitude, radioAltitude + 500);
        simulator.set(boeing_ ? b38m::var::VerticalSpeed : a32x::var::VerticalSpeed, -700);
        simulator.set(boeing_ ? b38m::var::IndicatedAirspeed : a32x::var::IndicatedAirspeed, ias);
        simulator.set(boeing_ ? b38m::var::GearHandleDown : a32x::var::GearPosition, gearDown ? 1 : 0);
        simulator.set(boeing_ ? b38m::var::FlapsHandleIndex : a32x::var::Flaps, flaps);
        for (int i = 0; i < 20 && session->status().phase != domain::FlightPhase::Approach; ++i) {
            session->nextPhase();
            tickFor(500);
        }
        ASSERT_EQ(session->status().phase, domain::FlightPhase::Approach);
        tickFor(5000);
        voices.played.clear();
        simulator.executed.clear();
    }

    /** The captain says it, as heard by the model of `language` (empty: the voice language) */
    void say(const std::string& text, const std::string& language = {}) {
        recognizer.hear(text, 1.0, language);
        tickFor(300);
        tickFor(3000);
    }

    [[nodiscard]] bool inGrammar(const std::string& phrase, const std::string& language = "en") const {
        const auto found = recognizer.grammars.find(language);
        return found != recognizer.grammars.end() && contains(found->second, phrase);
    }
    [[nodiscard]] bool played(const std::string& phrase) const {
        return std::any_of(voices.played.begin(), voices.played.end(),
                           [&](const std::string& entry) { return entry.substr(entry.find(':') + 1) == phrase; });
    }
    [[nodiscard]] bool executedName(const std::string& name) const {
        return std::any_of(simulator.executed.begin(), simulator.executed.end(),
                           [&](const domain::CockpitAction& action) { return action.name == name; });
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

    bool boeing_ = true;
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

}  // namespace

TEST_F(CrewSessionApproachVoiceTest, GoAroundFlapsWithTheGearDownStartsTheGoAroundOfThe737) {
    start(true);
    approach(800, true, 7, 145);
    EXPECT_TRUE(inGrammar("go around flaps fifteen"));
    EXPECT_TRUE(inGrammar("go around flaps"));
    say("go around flaps");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::GoAround);
    EXPECT_TRUE(played("flapsFifteen"));
    EXPECT_FALSE(played("goAroundFlapsFifteen"));  // the captain said it himself
    EXPECT_TRUE(log.contains("accepted, command"));
    EXPECT_TRUE(executedName("FLAPS_SET"));
}

TEST_F(CrewSessionApproachVoiceTest, GoAroundFlapsFifteenIsHeardToo) {
    start(true);
    approach(800, true, 7, 145);
    say("go around flaps fifteen");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::GoAround);
}

TEST_F(CrewSessionApproachVoiceTest, GoAroundIsNotInTheGrammarWithTheGearUp) {
    start(true);
    approach(1500, false, 3, 180);
    EXPECT_FALSE(inGrammar("go around flaps"));
    say("go around flaps");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Approach);
    EXPECT_FALSE(played("flapsFifteen"));
}

TEST_F(CrewSessionApproachVoiceTest, ContinueAtTheMinimumsIsAnsweredCheck) {
    start(true);
    approach(800, true, 7, 145);
    simulator.set(b38m::var::RadioAltitude, 800);
    tickFor(500);
    EXPECT_FALSE(inGrammar("continue"));  // far from the minimums
    simulator.set(b38m::var::RadioAltitude, 260);
    tickFor(500);
    ASSERT_TRUE(inGrammar("continue"));
    say("continue");
    EXPECT_TRUE(played("check"));
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Approach);
    EXPECT_TRUE(log.contains("accepted, command"));
}

TEST_F(CrewSessionApproachVoiceTest, TheGearDownIsGivenAtAnyTimeOfTheApproachOfThe737) {
    start(true);
    approach(2500, false, 0, 200);
    ASSERT_TRUE(inGrammar("gear down"));
    say("gear down");
    EXPECT_TRUE(executedName("GEAR_DOWN"));
    EXPECT_TRUE(played("gearDown"));
    // done: no longer in the grammar
    simulator.set(b38m::var::GearHandleDown, 1);
    tickFor(500);
    EXPECT_FALSE(inGrammar("gear down"));
}

TEST_F(CrewSessionApproachVoiceTest, TheGearDownIsGivenAtAnyTimeOfTheApproachOfTheA320) {
    start(false);
    approach(2500, false, 0, 200);
    ASSERT_TRUE(inGrammar("gear down"));
    say("gear down");
    EXPECT_TRUE(played("gearDown"));
    EXPECT_NE(std::find_if(simulator.executed.begin(), simulator.executed.end(),
                           [](const domain::CockpitAction& action) { return action.name == a32x::var::GearLever; }),
              simulator.executed.end());
}

TEST_F(CrewSessionApproachVoiceTest, GoAroundFlapsStartsTheGoAroundOfTheA320WithSpeedCheck) {
    start(false);
    approach(800, true, 4, 140);
    EXPECT_TRUE(inGrammar("go around flaps"));
    say("go around flaps");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::GoAround);
    EXPECT_TRUE(played("speedCheck"));
    EXPECT_TRUE(played("flapsThree"));
}

TEST_F(CrewSessionApproachVoiceTest, TheSpanishVoiceGivesTheGoAroundAndTheContinueInSpanish) {
    start(true, "es");
    approach(800, true, 7, 145);
    ASSERT_TRUE(inGrammar("motor y al aire flap", "es"));
    ASSERT_TRUE(inGrammar("motor y al aire flap quince", "es"));
    EXPECT_FALSE(inGrammar("a la vista sigo", "es"));  // far from the minimums
    simulator.set(b38m::var::RadioAltitude, 250);
    tickFor(500);
    EXPECT_TRUE(inGrammar("a la vista sigo", "es"));
    EXPECT_TRUE(inGrammar("sigo", "es"));

    say("sigo", "es");
    EXPECT_TRUE(played("check"));
    voices.played.clear();
    say("a la vista sigo", "es");
    EXPECT_TRUE(played("check"));

    voices.played.clear();
    say("motor y al aire flap", "es");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::GoAround);
    EXPECT_TRUE(played("flapsFifteen"));
}
