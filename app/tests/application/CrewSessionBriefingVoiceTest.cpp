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

/** The 737 cold on the ramp in the voice recognition mode, the microphone on: the takeoff briefing is offered */
class CrewSessionBriefingVoiceTest : public ::testing::Test {
protected:
    CrewSessionBriefingVoiceTest() {
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.operationMode = app::OperationMode::VoiceRecognition;
        registry.add(std::make_unique<b38m::B38mModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        session->attachVoiceRecognition(&recognizer, &softMute, &log);

        simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
        simulator.set(var::OnGround, 1);
        simulator.set(var::ParkingBrake, 1);
        tick();
        session->startFlight();
        tick();
        session->pressPrimary();  // the microphone on
        tickUntilQuiet();
    }

    void tick(domain::TimeMs advanceMs = 100) {
        clock.now += advanceMs;
        session->tick();
    }

    void tickUntilQuiet() {
        for (int i = 0; i < 300; ++i) {
            tick();
        }
    }

    /** The captain says it once the cockpit is quiet */
    void say(const std::string& text) {
        tickUntilQuiet();
        recognizer.hear(text);
        tick();
        tick();
    }

    [[nodiscard]] int played(const std::string& entry) const {
        return static_cast<int>(std::count(voices.played.begin(), voices.played.end(), entry));
    }

    void startBriefing() {
        say("are you ready for the departure briefing");
        tickUntilQuiet();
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

bool logHas(const app::CrewStatusView& status, const std::string& text) {
    return std::any_of(status.log.begin(), status.log.end(),
                       [&](const app::LogEntry& entry) { return entry.text.find(text) != std::string::npos; });
}

}  // namespace

TEST_F(CrewSessionBriefingVoiceTest, TheStartPhraseIsInTheGrammarWhileTheTakeoffBriefingIsAvailable) {
    ASSERT_TRUE(session->status().takeoffBriefingAvailable);
    const auto& grammar = recognizer.grammar;
    EXPECT_NE(std::find(grammar.begin(), grammar.end(), "are you ready for the departure briefing"), grammar.end());
    EXPECT_EQ(std::find(grammar.begin(), grammar.end(), "are you ready for the approach briefing"), grammar.end());
}

TEST_F(CrewSessionBriefingVoiceTest, TheApproachBriefingIsNotStartedOnTheRamp) {
    say("are you ready for the approach briefing");
    EXPECT_FALSE(recognizer.dictation);
    EXPECT_EQ(played("female:goAhead"), 0);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
}

TEST_F(CrewSessionBriefingVoiceTest, ASpokenBriefingFromTheStartPhraseToTheClosingPhrase) {
    startBriefing();
    EXPECT_TRUE(recognizer.dictation);
    EXPECT_EQ(played("female:goAhead"), 1);
    EXPECT_EQ(played("male:brReadyDeparture"), 0);  // the captain asked himself
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::Dictating);
    EXPECT_EQ(session->status().voice.briefingName, "departure");

    say("runway two seven left flaps five");
    say("vee one one four five rotate one four nine vee two one five two");
    say("initial altitude five thousand qnh one zero one three");
    say("in case of engine failure before v one we reject after v one we continue");
    EXPECT_TRUE(recognizer.dictation);
    EXPECT_FALSE(session->status().takeoffBriefingDone);

    say("any questions");
    EXPECT_FALSE(recognizer.dictation);  // the grammar is back
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::AwaitingCompletion);
    EXPECT_TRUE(logHas(session->status(), "Briefing understood: "));
    EXPECT_TRUE(logHas(session->status(), "runway 27L"));
    EXPECT_TRUE(logHas(session->status(), "v1 145"));
    EXPECT_TRUE(logHas(session->status(), "initialAltitude 5000"));
    tickUntilQuiet();
    EXPECT_EQ(played("female:noQuestions"), 1);
    // not done yet: the crew waits for the captain to close it, and the hint says so
    EXPECT_FALSE(session->status().takeoffBriefingDone);
    EXPECT_EQ(session->status().voice.say, (std::vector<std::string>{"departure briefing complete"}));
    EXPECT_NE(std::find(recognizer.grammar.begin(), recognizer.grammar.end(), "departure briefing complete"),
              recognizer.grammar.end());

    const auto spoken = voices.played.size();
    say("departure briefing complete");
    tickUntilQuiet();
    EXPECT_TRUE(session->status().takeoffBriefingDone);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
    EXPECT_TRUE(logHas(session->status(), "Briefing"));
    // nothing is read again, nothing is said after the closing phrase
    EXPECT_EQ(voices.played.size(), spoken);
    EXPECT_EQ(played("female:goAhead"), 1);
    EXPECT_EQ(played("female:noQuestions"), 1);
    EXPECT_EQ(played("male:brDepartureCompleted"), 0);
    // and the start phrase is not offered any more
    EXPECT_EQ(std::find(recognizer.grammar.begin(), recognizer.grammar.end(), "are you ready for the departure briefing"),
              recognizer.grammar.end());
}

TEST_F(CrewSessionBriefingVoiceTest, ThePhraseThatClosesTheBriefingAlsoWorksInThePastTense) {
    startBriefing();
    say("runway two seven left any questions");
    say("departure briefing completed");
    EXPECT_TRUE(session->status().takeoffBriefingDone);
}

TEST_F(CrewSessionBriefingVoiceTest, TheSecondaryButtonCancelsTheDictation) {
    startBriefing();
    say("runway two seven left");
    session->pressSecondary();
    tick();
    EXPECT_FALSE(recognizer.dictation);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
    EXPECT_FALSE(session->status().takeoffBriefingDone);
    EXPECT_TRUE(logHas(session->status(), "Briefing cancelled"));
    // the briefing can be started again
    startBriefing();
    EXPECT_TRUE(recognizer.dictation);
}

TEST_F(CrewSessionBriefingVoiceTest, TheSecondaryButtonCancelsTheWaitForTheClosingPhrase) {
    startBriefing();
    say("any questions");
    session->pressSecondary();
    tick();
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
    say("departure briefing complete");
    EXPECT_FALSE(session->status().takeoffBriefingDone);
}

TEST_F(CrewSessionBriefingVoiceTest, TheCaptainCanCancelAloud) {
    startBriefing();
    say("cancel briefing");
    EXPECT_FALSE(recognizer.dictation);
    EXPECT_FALSE(session->status().takeoffBriefingDone);
}

TEST_F(CrewSessionBriefingVoiceTest, ABriefingLeftAloneIsDroppedAfterTheTimeout) {
    startBriefing();
    say("runway two seven left");
    tick(app::CrewSession::BRIEFING_TIMEOUT_MS + 1000);
    EXPECT_FALSE(recognizer.dictation);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
    EXPECT_TRUE(logHas(session->status(), "timeout"));
    EXPECT_FALSE(session->status().takeoffBriefingDone);
}

TEST_F(CrewSessionBriefingVoiceTest, WhatIsSaidWhileTheFirstOfficerAnswersIsNotPartOfTheBriefing) {
    say("are you ready for the departure briefing");
    // "Go ahead" is being played: the microphone is deaf, the utterance is dropped
    recognizer.hear("any questions");
    tick();
    tick();
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::Dictating);
    EXPECT_TRUE(recognizer.dictation);
}

TEST_F(CrewSessionBriefingVoiceTest, WithTheButtonModeNothingChanges) {
    auto changed = session->settings();
    changed.operationMode = app::OperationMode::Button;
    session->updateSettings(changed);
    tick();
    recognizer.hear("are you ready for the departure briefing");
    tick();
    tick();
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
    session->performBriefing(domain::BriefingKind::Takeoff, {{"runway", "27L"}});
    tick();
    EXPECT_TRUE(session->status().takeoffBriefingDone);
}

// What the captain typed in the form has precedence over the dictation

TEST_F(CrewSessionBriefingVoiceTest, WhatWasTypedInTheFormIsNotOverwrittenByTheDictation) {
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", "09R"}, {"initialAltitude", "4000"}});
    tick();
    startBriefing();
    say("runway two seven left flaps five");
    say("initial altitude five thousand qnh one zero one three");
    say("any questions");
    // the log says what was left out
    EXPECT_TRUE(logHas(session->status(), "ignored, typed in the form: initialAltitude 5000, runway 27L"));
    EXPECT_TRUE(logHas(session->status(), "flaps 5"));
    EXPECT_TRUE(logHas(session->status(), "qnh 1013"));
    tickUntilQuiet();
    say("departure briefing complete");
    tickUntilQuiet();
    ASSERT_TRUE(session->status().takeoffBriefingDone);
    const auto* values = session->performedBriefing(domain::BriefingKind::Takeoff);
    ASSERT_NE(values, nullptr);
    EXPECT_EQ(values->at("runway"), "09R");
    EXPECT_EQ(values->at("initialAltitude"), "4000");
    EXPECT_EQ(values->at("flaps"), "5");  // not typed: the dictation fills it
    EXPECT_EQ(values->at("qnh"), "1013");
}

TEST_F(CrewSessionBriefingVoiceTest, TheDictationFillsTheFieldsThatWereNotTypedOrWereCleared) {
    // an empty value is not typed
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", ""}});
    tick();
    startBriefing();
    say("runway two seven left any questions");
    EXPECT_FALSE(logHas(session->status(), "ignored"));
    say("departure briefing complete");
    tickUntilQuiet();
    const auto* values = session->performedBriefing(domain::BriefingKind::Takeoff);
    ASSERT_NE(values, nullptr);
    EXPECT_EQ(values->at("runway"), "27L");
}

TEST_F(CrewSessionBriefingVoiceTest, ADraftThatWasClearedDoesNotProtectAnything) {
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", "09R"}});
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {});  // the form was closed
    tick();
    startBriefing();
    say("runway two seven left any questions");
    say("departure briefing complete");
    tickUntilQuiet();
    EXPECT_EQ(session->performedBriefing(domain::BriefingKind::Takeoff)->at("runway"), "27L");
}

TEST_F(CrewSessionBriefingVoiceTest, TypedValuesWinOverTheDefaultsToo) {
    // a field typed and not said: the typed value, not the default of the aircraft
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"vr", "141"}});
    tick();
    startBriefing();
    say("runway two seven left any questions");
    EXPECT_FALSE(logHas(session->status(), "default used: vr"));
    say("departure briefing complete");
    tickUntilQuiet();
    EXPECT_EQ(session->performedBriefing(domain::BriefingKind::Takeoff)->at("vr"), "141");
}

// The form shows again what was typed, said or performed when it is opened later (the EFB app was closed and reopened)

namespace {

const app::BriefingField* fieldOf(const std::vector<app::BriefingField>& fields, const std::string& key) {
    const auto found = std::find_if(fields.begin(), fields.end(), [&](const auto& field) { return field.key == key; });
    return found == fields.end() ? nullptr : &*found;
}

}  // namespace

TEST_F(CrewSessionBriefingVoiceTest, TheFormShowsWhatWasTypedWhenItIsOpenedAgain) {
    const auto freshFields = session->briefingFields(domain::BriefingKind::Takeoff);
    const auto fresh = fieldOf(freshFields, "runway");
    ASSERT_NE(fresh, nullptr);
    EXPECT_FALSE(fresh->typed);
    const std::string defaultRunway = fresh->defaultValue;

    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", "09R"}, {"initialAltitude", "4000"}});
    tickUntilQuiet();  // the form was closed, a good while later it is opened again
    const auto fields = session->briefingFields(domain::BriefingKind::Takeoff);
    ASSERT_NE(fieldOf(fields, "runway"), nullptr);
    EXPECT_EQ(fieldOf(fields, "runway")->defaultValue, "09R");
    EXPECT_TRUE(fieldOf(fields, "runway")->typed);
    EXPECT_EQ(fieldOf(fields, "initialAltitude")->defaultValue, "4000");
    EXPECT_FALSE(fieldOf(fields, "flaps")->typed);
    EXPECT_NE(defaultRunway, "09R");
    // the approach form is another one
    const auto approach = session->briefingFields(domain::BriefingKind::Approach);
    EXPECT_FALSE(std::any_of(approach.begin(), approach.end(), [](const auto& field) { return field.typed; }));
}

TEST_F(CrewSessionBriefingVoiceTest, WhatWasSaidIsShownInTheFormAndWhatWasTypedWinsOverIt) {
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", "09R"}});
    tick();
    startBriefing();
    say("runway two seven left flaps ten");
    say("any questions");
    const auto fields = session->briefingFields(domain::BriefingKind::Takeoff);
    EXPECT_EQ(fieldOf(fields, "runway")->defaultValue, "09R");  // typed over said
    EXPECT_TRUE(fieldOf(fields, "runway")->typed);
    EXPECT_EQ(fieldOf(fields, "flaps")->defaultValue, "10");  // said
    EXPECT_FALSE(fieldOf(fields, "flaps")->typed);
}

TEST_F(CrewSessionBriefingVoiceTest, ThePerformedBriefingStaysInTheFormAndThePerformedDraftIsGone) {
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", "09R"}});
    tick();
    session->performBriefing(domain::BriefingKind::Takeoff, {{"runway", "09R"}, {"flaps", "10"}});
    tickUntilQuiet();
    ASSERT_TRUE(session->status().takeoffBriefingDone);
    const auto fields = session->briefingFields(domain::BriefingKind::Takeoff);
    EXPECT_EQ(fieldOf(fields, "flaps")->defaultValue, "10");
    EXPECT_EQ(fieldOf(fields, "runway")->defaultValue, "09R");
    EXPECT_FALSE(fieldOf(fields, "runway")->typed);  // the draft went away with the briefing
}

TEST_F(CrewSessionBriefingVoiceTest, TheDraftIsKeptUntilTheFlightIsResetAndNoNewFlightInheritsIt) {
    const auto typedRunway = [this] {
        const auto fields = session->briefingFields(domain::BriefingKind::Takeoff);
        return fieldOf(fields, "runway")->typed;
    };
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", "09R"}});
    tickUntilQuiet();
    EXPECT_TRUE(typedRunway());
    session->resetFlight();
    tick();
    EXPECT_FALSE(typedRunway());

    // typed with no flight, the flight starts: it does not belong to it
    session->setBriefingDraft(domain::BriefingKind::Takeoff, {{"runway", "10"}});
    tick();
    session->startFlight();
    tick();
    EXPECT_FALSE(typedRunway());
}
