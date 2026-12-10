#include <gtest/gtest.h>

#include "application/VoiceControl.h"
#include "application/voice/SpeechText.h"
#include "fakes/VoiceFakes.h"

using namespace vc;
using Outcome = app::VoiceHeard::Outcome;

namespace {

class VoiceControlTest : public ::testing::Test {
protected:
    VoiceControlTest() {
        settings.operationMode = app::OperationMode::VoiceRecognition;
        settings.softMuteButton = {app::ButtonBinding::Kind::Keyboard, "F9"};
        settings.audioInputDevice = "Headset";
        control.attach(&recognizer, &softMute, &log);
        control.configure(settings);
        control.setPrimaryPhrases({"Gear up."});
    }

    app::Settings settings;
    test::FakeSpeechRecognizer recognizer;
    test::FakeHoldObserver softMute;
    test::FakeDiagnosticLog log;
    app::VoiceControl control;
};

}  // namespace

TEST(SpeechText, NormalizesToLowercaseWords) {
    EXPECT_EQ(app::normalizeSpeech("Clear on the left."), "clear on the left");
    EXPECT_EQ(app::normalizeSpeech("  Line-up  "), "line up");
    EXPECT_EQ(app::normalizeSpeech("I R S switches?"), "i r s switches");
    EXPECT_EQ(app::normalizeSpeech("Flaps  FIVE, green light."), "flaps five green light");
    EXPECT_EQ(app::normalizeSpeech("!?"), "");
}

TEST_F(VoiceControlTest, TheMicrophoneIsMutedAtStartAndOpenedByThePrimaryButton) {
    EXPECT_TRUE(control.status().enabled);
    EXPECT_TRUE(control.status().hardMuted);
    EXPECT_FALSE(control.status().listening());
    EXPECT_FALSE(recognizer.running());

    control.toggleHardMute();
    EXPECT_FALSE(control.status().hardMuted);
    EXPECT_TRUE(control.status().listening());
    EXPECT_TRUE(recognizer.running());
    EXPECT_EQ(recognizer.device, "Headset");

    control.toggleHardMute();
    EXPECT_TRUE(control.status().hardMuted);
    EXPECT_FALSE(recognizer.running());
    EXPECT_EQ(recognizer.stops, 1);
}

TEST_F(VoiceControlTest, ButtonModeNeverOpensTheMicrophone) {
    app::Settings buttons;
    control.configure(buttons);
    EXPECT_FALSE(control.status().enabled);
    control.toggleHardMute();
    EXPECT_FALSE(recognizer.running());
    EXPECT_EQ(softMute.binding.kind, app::ButtonBinding::Kind::None);
}

TEST_F(VoiceControlTest, LeavingVoiceModeClosesTheMicrophoneAndItStartsMutedAgain) {
    control.toggleHardMute();
    ASSERT_TRUE(recognizer.running());
    control.configure(app::Settings{});
    EXPECT_FALSE(recognizer.running());

    control.configure(settings);
    EXPECT_TRUE(control.status().hardMuted);
    EXPECT_FALSE(recognizer.running());
}

TEST_F(VoiceControlTest, TheSoftMuteButtonIsObservedAndSuspendsTheRecognizer) {
    EXPECT_EQ(softMute.binding, settings.softMuteButton);
    control.toggleHardMute();

    softMute.hold(true);
    EXPECT_TRUE(control.status().softMuted);
    EXPECT_FALSE(control.status().listening());
    EXPECT_TRUE(recognizer.suspended);
    EXPECT_TRUE(recognizer.running());  // the microphone stays open, nothing is heard

    softMute.hold(false);
    EXPECT_FALSE(control.status().softMuted);
    EXPECT_TRUE(control.status().listening());
    EXPECT_FALSE(recognizer.suspended);
}

TEST_F(VoiceControlTest, WhatIsRecognizedWhileMutedIsIgnored) {
    control.toggleHardMute();
    softMute.hold(true);
    recognizer.hear("gear up");
    const auto heard = control.poll();
    ASSERT_EQ(heard.size(), 1u);
    EXPECT_EQ(heard[0].outcome, Outcome::Muted);
    EXPECT_FALSE(heard[0].accepted());
}

TEST_F(VoiceControlTest, ThePhraseOfThePrimaryActionIsPrimary) {
    control.toggleHardMute();
    recognizer.hear("gear up", 0.97);
    const auto heard = control.poll();
    ASSERT_EQ(heard.size(), 1u);
    EXPECT_EQ(heard[0].outcome, Outcome::Primary);
    EXPECT_TRUE(heard[0].accepted());
    EXPECT_DOUBLE_EQ(heard[0].confidence, 0.97);
    EXPECT_TRUE(log.contains("gear up"));
    EXPECT_NE(control.status().lastHeard.find("primary action"), std::string::npos);
}

TEST_F(VoiceControlTest, OtherPhrasesAndWordsOutsideTheGrammarDoNothing) {
    control.toggleHardMute();
    recognizer.hear("say again");           // a global word: understood, no action
    recognizer.hear("flaps [unk]");         // not in the grammar
    recognizer.hear("gear up", 0.3);        // not sure enough
    recognizer.hear("stand by");
    recognizer.hear("gear down");           // words of a phrase of another moment, not a phrase of the grammar
    const auto heard = control.poll();
    ASSERT_EQ(heard.size(), 5u);
    EXPECT_EQ(heard[0].outcome, Outcome::NoAction);
    EXPECT_EQ(heard[1].outcome, Outcome::Unknown);
    EXPECT_EQ(heard[2].outcome, Outcome::LowConfidence);
    EXPECT_EQ(heard[3].outcome, Outcome::NoAction);
    EXPECT_EQ(heard[4].outcome, Outcome::Unknown);
}

TEST_F(VoiceControlTest, TheGrammarIsWhatCanBeSaidNowPlusTheGlobalWords) {
    control.toggleHardMute();
    EXPECT_EQ(recognizer.grammar, (std::vector<std::string>{"gear up", "say again", "stand by"}));
    EXPECT_EQ(control.status().say, (std::vector<std::string>{"gear up"}));

    const int changes = recognizer.grammarChanges;
    control.setPrimaryPhrases({"Gear up"});  // same phrases: the engine is left alone
    EXPECT_EQ(recognizer.grammarChanges, changes);

    control.setPrimaryPhrases({"Flaps five.", "Flaps one."});
    EXPECT_EQ(recognizer.grammar, (std::vector<std::string>{"flaps five", "flaps one", "say again", "stand by"}));

    control.setPrimaryPhrases({});
    EXPECT_EQ(recognizer.grammar, (std::vector<std::string>{"say again", "stand by"}));
}

TEST_F(VoiceControlTest, WithoutEngineTheModeReportsWhy) {
    recognizer.isAvailable = false;
    control.configure(settings);
    EXPECT_FALSE(control.status().available);
    EXPECT_EQ(control.status().unavailableReason, "no model");
    control.toggleHardMute();
    EXPECT_FALSE(recognizer.running());
    EXPECT_FALSE(control.status().listening());
}

TEST(VoiceControlWithoutRecognizer, ReportsNoSpeechRecognizer) {
    app::VoiceControl control;
    app::Settings settings;
    settings.operationMode = app::OperationMode::VoiceRecognition;
    control.configure(settings);
    EXPECT_TRUE(control.status().enabled);
    EXPECT_FALSE(control.status().available);
    EXPECT_FALSE(control.status().unavailableReason.empty());
    control.toggleHardMute();
    EXPECT_TRUE(control.poll().empty());
}

TEST_F(VoiceControlTest, ChangingTheDeviceRestartsTheMicrophone) {
    control.toggleHardMute();
    ASSERT_EQ(recognizer.starts, 1);
    settings.audioInputDevice = "Microphone";
    control.configure(settings);
    EXPECT_EQ(recognizer.starts, 2);
    EXPECT_EQ(recognizer.device, "Microphone");
    EXPECT_TRUE(recognizer.running());
}
