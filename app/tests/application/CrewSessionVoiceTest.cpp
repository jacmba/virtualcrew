#include <gtest/gtest.h>

#include <algorithm>

#include "aircraft/b38m/B38mModule.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/CrewSession.h"
#include "fakes/Fakes.h"
#include "fakes/VoiceFakes.h"

using namespace vc;
namespace var = vc::b38m::var;

namespace {

/** The 737 on the ground taxiing: the BEFORE TAXI checklist is offered */
class CrewSessionVoiceTest : public ::testing::Test {
protected:
    CrewSessionVoiceTest() {
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.operationMode = app::OperationMode::VoiceRecognition;
        settings.stored.softMuteButton = {app::ButtonBinding::Kind::Keyboard, "F9"};
        voices.texts = {{"beforeTaxiChecklist", "Before taxi checklist."}};
        registry.add(std::make_unique<b38m::B38mModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        session->attachVoiceRecognition(&recognizer, &softMute, &log);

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
    }

    void tick(domain::TimeMs advanceMs = 100) {
        clock.now += advanceMs;
        session->tick();
    }

    /** Until the cockpit has said everything it had to say */
    void tickUntilQuiet() {
        for (int i = 0; i < 300; ++i) {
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

TEST_F(CrewSessionVoiceTest, TheStatusShowsTheModeTheMuteAndWhatToSay) {
    const auto& voice = session->status().voice;
    EXPECT_TRUE(voice.enabled);
    EXPECT_TRUE(voice.available);
    EXPECT_TRUE(voice.hardMuted);
    EXPECT_EQ(voice.say, (std::vector<std::string>{"before taxi checklist"}));
    EXPECT_EQ(session->audioInputDevices(), (std::vector<std::string>{"Microphone", "Headset"}));
}

TEST_F(CrewSessionVoiceTest, ThePrimaryButtonTogglesTheHardMuteAndDoesNotPressThePrimaryAction) {
    session->pressPrimary();
    tick();
    EXPECT_FALSE(session->status().voice.hardMuted);
    EXPECT_TRUE(recognizer.running());
    EXPECT_TRUE(session->status().checklistName.empty());
    EXPECT_TRUE(voices.played.empty());

    session->pressPrimary();
    tick();
    EXPECT_TRUE(session->status().voice.hardMuted);
    EXPECT_FALSE(recognizer.running());
}

TEST_F(CrewSessionVoiceTest, TheSpokenPhraseDoesWhatThePrimaryButtonDoesWithoutTheRecordedVoiceOfTheCaptain) {
    session->pressPrimary();
    tick();
    recognizer.hear("before taxi checklist", 0.95);
    tick();  // heard
    tick();  // the command runs
    tick(2000);

    EXPECT_EQ(session->status().checklistName, "BEFORE TAXI");
    // the captain said it himself: only the first officer is heard
    EXPECT_NE(std::find(voices.played.begin(), voices.played.end(), "female:clGenerators"), voices.played.end());
    EXPECT_EQ(std::find(voices.played.begin(), voices.played.end(), "male:beforeTaxiChecklist"), voices.played.end());
    EXPECT_TRUE(log.contains("accepted, primary action"));
}

TEST_F(CrewSessionVoiceTest, NothingHappensWhileMutedOrForAnotherPhraseOrWithLowConfidence) {
    // hard muted: the microphone is closed, anything that arrives is ignored
    recognizer.hear("before taxi checklist");
    tick();
    tick();
    EXPECT_TRUE(session->status().checklistName.empty());

    session->pressPrimary();
    tick();
    softMute.hold(true);  // talking to ATC
    recognizer.hear("before taxi checklist");
    tick();
    tick();
    EXPECT_TRUE(session->status().checklistName.empty());
    softMute.hold(false);

    recognizer.hear("before takeoff checklist");  // not what can be said now
    recognizer.hear("before taxi checklist", 0.2);
    recognizer.hear("before [unk] checklist");
    tick();
    tick();
    EXPECT_TRUE(session->status().checklistName.empty());
    EXPECT_TRUE(voices.played.empty());
}

TEST_F(CrewSessionVoiceTest, TheChecklistResponseIsSpokenToo) {
    session->pressPrimary();
    tick();
    recognizer.hear("before taxi checklist");
    tick();
    tick();
    tick(3000);
    ASSERT_EQ(session->status().checklistStep, domain::ChecklistStep::AwaitingResponse);
    // the item to respond to: its response is what can be said
    EXPECT_FALSE(session->status().voice.say.empty());
    const auto response = session->status().voice.say.front();

    voices.played.clear();
    recognizer.hear(response);
    tick();
    tick();
    tick(100);
    for (const auto& line : voices.played) {
        EXPECT_NE(line.rfind("male:", 0), 0u) << "the captain's recorded voice was played: " << line;
    }
}

TEST_F(CrewSessionVoiceTest, AChecklistResponseCanAlwaysBeGivenAsChecked) {
    session->pressPrimary();
    tick();
    recognizer.hear("before taxi checklist");
    tick();
    tick();
    tickUntilQuiet();  // the challenge read
    ASSERT_EQ(session->status().checklistStep, domain::ChecklistStep::AwaitingResponse);
    const auto& say = session->status().voice.say;
    ASSERT_FALSE(say.empty());
    EXPECT_EQ(say.back(), "checked");
    const auto item = session->status().checklistItem;

    recognizer.hear("checked");
    tick();
    tick();
    tick(100);
    EXPECT_NE(session->status().checklistItem, item);  // answered: the reading went on
}

TEST_F(CrewSessionVoiceTest, AChecklistResponseCanBeGivenInTheShortFormOfTheItem) {
    voices.texts["respIdleDetent"] = "Idle detent.";
    session->pressPrimary();
    tick();
    recognizer.hear("before taxi checklist");
    tick();
    tick();
    tickUntilQuiet();
    // the items before the engine start levers are answered as "checked"
    for (int i = 0; i < 12 && session->status().voice.say.front() != "idle detent"; ++i) {
        recognizer.hear("checked");
        tick();
        tick();
        tick(100);
        tickUntilQuiet();
    }
    ASSERT_EQ(session->status().voice.say, (std::vector<std::string>{"idle detent", "checked"}));
    // the hint stays short: the short form is in the grammar only
    EXPECT_TRUE(std::find(recognizer.grammar.begin(), recognizer.grammar.end(), "idle") != recognizer.grammar.end());
    const auto item = session->status().checklistItem;

    recognizer.hear("idle");
    tick();
    tick();
    tick(100);
    EXPECT_NE(session->status().checklistItem, item);  // answered: the reading went on
}

TEST_F(CrewSessionVoiceTest, WhatIsHeardWhileTheCrewSpeaksIsIgnored) {
    // the first officer reads the challenge through the speakers: the microphone hears it (or the captain answers
    // before the end), it is no response, and the item is still waiting for the captain once he is done
    session->pressPrimary();
    tick();
    recognizer.hear("before taxi checklist");
    tick();
    tick();  // the first challenge starts
    ASSERT_EQ(session->status().checklistStep, domain::ChecklistStep::AwaitingResponse);
    const auto item = session->status().checklistItem;
    EXPECT_TRUE(recognizer.suspended);  // the audio is dropped meanwhile

    recognizer.hear("checked");
    tick();
    tick();
    EXPECT_EQ(session->status().checklistItem, item);
    EXPECT_NE(session->status().voice.lastHeard.find("crew was speaking"), std::string::npos)
        << session->status().voice.lastHeard;

    tickUntilQuiet();
    EXPECT_FALSE(recognizer.suspended);
    EXPECT_EQ(session->status().checklistItem, item);
    EXPECT_EQ(session->status().checklistStep, domain::ChecklistStep::AwaitingResponse);
}

TEST_F(CrewSessionVoiceTest, APressOfThePrimaryButtonDuringTheChallengeIsIgnored) {
    auto settingsOff = session->settings();
    settingsOff.operationMode = app::OperationMode::Button;
    session->updateSettings(settingsOff);
    tick();
    session->pressPrimary();  // before taxi checklist
    tick();
    tick();
    ASSERT_EQ(session->status().checklistStep, domain::ChecklistStep::AwaitingResponse);
    const auto item = session->status().checklistItem;

    session->pressPrimary();  // too early: the first officer is still reading the challenge
    tick();
    tick();
    EXPECT_EQ(session->status().checklistItem, item);

    tickUntilQuiet();
    session->pressPrimary();  // the challenge is over: the response
    tick();
    tick();
    EXPECT_NE(session->status().checklistItem, item);
}

TEST_F(CrewSessionVoiceTest, WithoutTheVoiceModeThePrimaryButtonWorksAsBefore) {
    auto settingsOff = session->settings();
    settingsOff.operationMode = app::OperationMode::Button;
    session->updateSettings(settingsOff);
    tick();
    EXPECT_FALSE(session->status().voice.enabled);

    session->pressPrimary();
    tick();
    EXPECT_EQ(session->status().checklistName, "BEFORE TAXI");
    EXPECT_FALSE(recognizer.running());
}

TEST_F(CrewSessionVoiceTest, TheSettingsOfTheVoiceModeAreSavedAndTheSoftMuteBound) {
    EXPECT_EQ(softMute.binding, (app::ButtonBinding{app::ButtonBinding::Kind::Keyboard, "F9"}));
    auto changed = session->settings();
    changed.softMuteButton = {app::ButtonBinding::Kind::Joystick, "dev/4"};
    changed.audioInputDevice = "Headset";
    session->updateSettings(changed);
    tick();
    EXPECT_EQ(settings.stored.softMuteButton, changed.softMuteButton);
    EXPECT_EQ(settings.stored.audioInputDevice, "Headset");
    EXPECT_EQ(softMute.binding, changed.softMuteButton);
}
