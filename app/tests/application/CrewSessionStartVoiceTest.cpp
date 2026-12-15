// The captain starts the flight by voice: "let's get started" (English), "vamos al lío" or "empecemos" (Spanish). It does what
// the Start flight button does, for every aircraft, and only while no flight is in progress.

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

class CrewSessionStartVoiceTest : public ::testing::Test {
protected:
    void start(bool boeing, const std::string& language) {
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.operationMode = app::OperationMode::VoiceRecognition;
        settings.stored.voiceLanguage = language;
        settings.stored.softMuteButton = {app::ButtonBinding::Kind::Keyboard, "F9"};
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
        tick();
        session->pressPrimary();  // unmute
        tickFor(1000);
    }

    void say(const std::string& text) {
        recognizer.hear(text, 1.0);
        tickFor(300);
        tickFor(1000);
    }
    [[nodiscard]] bool inGrammar(const std::string& phrase) const {
        const auto found = recognizer.grammars.find(language());
        return found != recognizer.grammars.end() && contains(found->second, phrase);
    }
    [[nodiscard]] std::string language() const { return settings.stored.voiceLanguage; }
    void tick(domain::TimeMs advanceMs = 100) {
        clock.now += advanceMs;
        session->tick();
    }
    void tickFor(domain::TimeMs ms) {
        for (domain::TimeMs t = 0; t < ms; t += 100) {
            tick();
        }
    }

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

TEST_F(CrewSessionStartVoiceTest, LetsGetStartedStartsTheFlightOfThe737) {
    start(true, "en");
    ASSERT_EQ(session->status().phase, domain::FlightPhase::Idle);
    EXPECT_TRUE(inGrammar("let's get started"));
    say("let's get started");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Preflight);
    const auto& entries = session->status().log;
    EXPECT_TRUE(std::any_of(entries.begin(), entries.end(), [](const app::LogEntry& entry) {
        return entry.text.find("Flight started by voice") != std::string::npos;
    }));
}

TEST_F(CrewSessionStartVoiceTest, LetsGetStartedStartsTheFlightOfTheA320) {
    start(false, "en");
    say("let's get started");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Preflight);
}

TEST_F(CrewSessionStartVoiceTest, VamosAlLioStartsTheFlightInSpanish) {
    start(true, "es");
    ASSERT_EQ(session->status().phase, domain::FlightPhase::Idle);
    EXPECT_TRUE(inGrammar("vamos al lío"));
    say("vamos al lío");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Preflight);
}

TEST_F(CrewSessionStartVoiceTest, EmpecemosStartsTheFlightOfTheA320InSpanish) {
    start(false, "es");
    EXPECT_TRUE(inGrammar("empecemos"));
    say("empecemos");
    EXPECT_EQ(session->status().phase, domain::FlightPhase::Preflight);
}

TEST_F(CrewSessionStartVoiceTest, TheStartPhrasesAreOutOfTheGrammarOnceTheFlightHasStarted) {
    start(true, "en");
    say("let's get started");
    ASSERT_EQ(session->status().phase, domain::FlightPhase::Preflight);
    tickFor(1000);
    EXPECT_FALSE(inGrammar("let's get started"));
}
