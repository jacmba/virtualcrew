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

TEST_F(VoiceControlTest, AMicrophoneProblemIsShownWhileListeningAndClearsWithRealAudio) {
    EXPECT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::None);
    control.toggleHardMute();  // listening
    recognizer.problem = app::MicrophoneProblem::Silent;
    EXPECT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::None);  // known at the next poll
    control.poll();
    EXPECT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::Silent);
    EXPECT_NE(control.status().microphoneProblemText().find("antivirus"), std::string::npos);
    recognizer.problem = app::MicrophoneProblem::NoAudio;
    control.poll();
    EXPECT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::NoAudio);
    EXPECT_NE(control.status().microphoneProblemText().find("input device"), std::string::npos);
    recognizer.problem = app::MicrophoneProblem::None;  // real audio again
    control.poll();
    EXPECT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::None);
    EXPECT_TRUE(control.status().microphoneProblemText().empty());
}

TEST_F(VoiceControlTest, AMicrophoneProblemIsNotShownWhenTheMicrophoneIsClosed) {
    control.toggleHardMute();
    recognizer.problem = app::MicrophoneProblem::Silent;
    control.poll();
    ASSERT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::Silent);
    control.toggleHardMute();  // muted: the microphone closes
    EXPECT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::None);
    control.poll();
    EXPECT_EQ(control.status().microphoneProblem, app::MicrophoneProblem::None);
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

TEST_F(VoiceControlTest, VoiceRecognitionWorksInEnglishAndSpanishOtherLanguagesWorkAsButtonMode) {
    EXPECT_TRUE(app::voiceRecognitionAvailable("en"));
    EXPECT_TRUE(app::voiceRecognitionAvailable("es"));
    EXPECT_FALSE(app::voiceRecognitionAvailable("fr"));

    settings.voiceLanguage = "es";
    control.configure(settings);
    EXPECT_TRUE(control.status().enabled);
    EXPECT_EQ(recognizer.language, "es");

    settings.voiceLanguage = "fr";
    control.configure(settings);
    EXPECT_FALSE(control.status().enabled);
    control.toggleHardMute();
    EXPECT_FALSE(recognizer.running());
    EXPECT_TRUE(log.contains("not available for the voice language 'fr'"));

    const auto notices = log.lines.size();
    control.configure(settings);  // logged once, not at every change of the settings
    EXPECT_EQ(log.lines.size(), notices);

    settings.voiceLanguage = "en";  // back to English: voice recognition again
    control.configure(settings);
    EXPECT_TRUE(control.status().enabled);
}

namespace {

/** The Spanish voice: the checklists are English with a Spanish accent, everything else Spanish */
class VoiceControlSpanishTest : public ::testing::Test {
protected:
    VoiceControlSpanishTest() {
        settings.operationMode = app::OperationMode::VoiceRecognition;
        settings.voiceLanguage = "es";
        control.attach(&recognizer, &softMute, &log);
        control.configure(settings);
        control.toggleHardMute();
    }

    app::Settings settings;
    test::FakeSpeechRecognizer recognizer;
    test::FakeHoldObserver softMute;
    test::FakeDiagnosticLog log;
    app::VoiceControl control;
};

}  // namespace

TEST_F(VoiceControlSpanishTest, EachPhraseIsInTheGrammarOfTheModelOfItsLanguage) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Up and off.", "en"), app::RecognizedPhrase("checked", "en")},
                              {app::RecognizedPhrase("Tren arriba.")});
    EXPECT_EQ(recognizer.grammars.at("en"),
              (std::vector<std::string>{"up and off", "checked", "say again", "stand by"}));
    EXPECT_EQ(recognizer.grammars.at("es"),
              (std::vector<std::string>{"tren arriba", "repite", "repite por favor", "espera", "un momento"}));
    EXPECT_EQ(recognizer.language, "es");
    EXPECT_EQ(control.status().say, (std::vector<std::string>{"up and off", "checked"}));
}

namespace {

/** What the session offers at the flight control check: the label of the action and its other forms */
void offerFlightControlCheck(app::VoiceControl& control, const std::string& voiceLanguage) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Flight control check", "en")},
                              app::actionLabelVariants("flight control check", voiceLanguage));
}

}  // namespace

TEST_F(VoiceControlSpanishTest, TheFlightControlCheckIsHeardWithUnknownWordsAroundItAndInItsOtherForms) {
    offerFlightControlCheck(control, "es");
    // the results of the English model that were rejected in the log of the flight of 2026-12-12, and the like
    for (const char* heard : {"[unk] flight control check [unk]", "[unk] flight control check", "flight control check [unk]",
                              "flight control check", "[unk] [unk] flight control check [unk] [unk]", "control check",
                              "[unk] control check", "control check [unk]", "flight controls check",
                              "flight control checked", "[unk] flight controls checked [unk]"}) {
        recognizer.hear(heard, 1.0, "en");
    }
    recognizer.hear("prueba de mandos", 0.9, "es");
    recognizer.hear("[unk] prueba de controles de vuelo", 0.9, "es");
    const auto results = control.poll();
    ASSERT_EQ(results.size(), 13u);
    for (const auto& result : results) {
        EXPECT_EQ(result.outcome, Outcome::Primary) << result.text;
    }
}

TEST_F(VoiceControlSpanishTest, UnknownWordsAloneOrInsideAPhraseAreStillRejected) {
    offerFlightControlCheck(control, "es");
    for (const char* heard : {"[unk]", "[unk] [unk]", "[unk] [unk] [unk]", "[unk] 1", "[unk] flight [unk]",
                              "[unk] [unk] flight [unk]", "[unk] flight control [unk]", "flight [unk] check",
                              "flight flight by", "[unk] by again [unk]", "control"}) {
        recognizer.hear(heard, 1.0, "en");
    }
    const auto results = control.poll();
    ASSERT_EQ(results.size(), 11u);
    for (const auto& result : results) {
        EXPECT_EQ(result.outcome, Outcome::Unknown) << result.text;
    }
}

TEST_F(VoiceControlTest, TheFlightControlCheckIsHeardWithUnknownWordsAroundItInEnglishToo) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Flight control check", "en")},
                              app::actionLabelVariants("flight control check", "en"));
    recognizer.hear("[unk] flight control check [unk]");
    recognizer.hear("control check");
    recognizer.hear("[unk] flight controls check");
    recognizer.hear("prueba de mandos");  // Spanish forms only for the Spanish voice
    recognizer.hear("[unk] flight [unk]");
    control.toggleHardMute();
    const auto results = control.poll();
    ASSERT_EQ(results.size(), 5u);
    EXPECT_EQ(results[0].outcome, Outcome::Primary);
    EXPECT_EQ(results[1].outcome, Outcome::Primary);
    EXPECT_EQ(results[2].outcome, Outcome::Primary);
    EXPECT_EQ(results[3].outcome, Outcome::Unknown);
    EXPECT_EQ(results[4].outcome, Outcome::Unknown);
}

TEST(SpeechWords, TheBriefingsHaveTwoNamesInSpanish) {
    const auto contains = [](const std::vector<std::string>& list, const std::string& text) {
        return std::find(list.begin(), list.end(), text) != list.end();
    };
    const auto departure = app::briefingStartPhrases("es", true);
    EXPECT_TRUE(contains(departure, "preparado para el briefing de salida"));
    EXPECT_TRUE(contains(departure, "est\xC3\xA1s listo para el briefing de despegue"));
    EXPECT_FALSE(contains(departure, "preparado para el briefing de llegada"));
    const auto approach = app::briefingStartPhrases("es", false);
    EXPECT_TRUE(contains(approach, "preparado para el briefing de aproximaci\xC3\xB3n"));
    EXPECT_TRUE(contains(approach, "listo para el briefing de llegada"));
    EXPECT_FALSE(contains(approach, "preparado para el briefing de despegue"));
    // English has its own, unchanged
    EXPECT_EQ(app::briefingStartPhrases("en", true).size(), 2u);

    const auto closing = app::briefingCompletion("es", true);
    EXPECT_EQ(closing.say, "briefing de salida completado");
    EXPECT_TRUE(contains(closing.alsoAccepted, "briefing de salida completo"));
    EXPECT_TRUE(contains(closing.alsoAccepted, "briefing de despegue completado"));
    EXPECT_TRUE(contains(closing.alsoAccepted, "briefing de despegue completo"));
    EXPECT_FALSE(contains(closing.alsoAccepted, closing.say));
    const auto arrival = app::briefingCompletion("es", false);
    EXPECT_EQ(arrival.say, "briefing de aproximaci\xC3\xB3n completado");
    EXPECT_TRUE(contains(arrival.alsoAccepted, "briefing de llegada completado"));
    EXPECT_TRUE(contains(arrival.alsoAccepted, "briefing de llegada completo"));
}

TEST(SpeechWords, TheTakeoffCallIsAlsoSaidTakeoffInSpanishOnly) {
    const auto spanish = app::orderPhraseVariants("takeoff", "es");
    ASSERT_EQ(spanish.size(), 1u);
    EXPECT_EQ(spanish.front().text, "takeoff");
    EXPECT_EQ(spanish.front().language, "en");  // the English model hears it
    EXPECT_TRUE(spanish.front().recognized);
    EXPECT_TRUE(app::orderPhraseVariants("takeoff", "en").empty());
    EXPECT_TRUE(app::orderPhraseVariants("gearUp", "es").empty());
}

TEST_F(VoiceControlSpanishTest, TheTakeoffIsHeardAsDespegueOrTakeoff) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Despegue.", "es")}, app::orderPhraseVariants("takeoff", "es"));
    // the grammar of each model: the Spanish word for the Spanish model, the English word for the English one
    EXPECT_NE(std::find(recognizer.grammars.at("es").begin(), recognizer.grammars.at("es").end(), "despegue"),
              recognizer.grammars.at("es").end());
    EXPECT_NE(std::find(recognizer.grammars.at("en").begin(), recognizer.grammars.at("en").end(), "takeoff"),
              recognizer.grammars.at("en").end());
    recognizer.hear("despegue", 0.9, "es");
    recognizer.hear("takeoff", 0.9, "en");
    recognizer.hear("take off", 0.9, "en");
    const auto results = control.poll();
    ASSERT_EQ(results.size(), 3u);
    EXPECT_EQ(results[0].outcome, Outcome::Primary);
    EXPECT_EQ(results[1].outcome, Outcome::Primary);
    EXPECT_EQ(results[2].outcome, Outcome::Unknown);
}

TEST_F(VoiceControlTest, TheBrakeCheckIsHeardWithRepeatedWordsAndUnknownWordsAroundIt) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Brake check", "en")}, app::actionLabelVariants("brake check", "en"));
    // the results of the flight of 2026-12-13 and the like
    for (const char* heard : {"brake check", "brake brake check", "[unk] brake check", "brake check [unk]", "brakes check",
                              "brake checked", "[unk] brake brake check [unk]", "brakes brake check"}) {
        recognizer.hear(heard);
    }
    recognizer.hear("[unk] brake [unk]");  // one word is not enough
    recognizer.hear("flight control check");
    control.toggleHardMute();
    const auto results = control.poll();
    ASSERT_EQ(results.size(), 10u);
    for (std::size_t i = 0; i < 8; ++i) {
        EXPECT_EQ(results[i].outcome, Outcome::Primary) << results[i].text;
    }
    EXPECT_EQ(results[8].outcome, Outcome::Unknown);
    EXPECT_EQ(results[9].outcome, Outcome::Unknown);
}

TEST(SpeechWords, TheUnknownWordsAtTheEndsAreDroppedWhenAPhraseIsLeft) {
    EXPECT_EQ(app::withoutEdgeUnknown("[unk] flight control check [unk]"), "flight control check");
    EXPECT_EQ(app::withoutEdgeUnknown("[unk] [unk] control check"), "control check");
    EXPECT_EQ(app::withoutEdgeUnknown("control check [unk] [unk]"), "control check");
    EXPECT_EQ(app::withoutEdgeUnknown("flight control check"), "flight control check");
    EXPECT_EQ(app::withoutEdgeUnknown("before [unk] checklist"), "before [unk] checklist");
    EXPECT_EQ(app::withoutEdgeUnknown("[unk] before [unk] checklist [unk]"), "before [unk] checklist");
    // one word left, or none: not enough to be a phrase
    EXPECT_EQ(app::withoutEdgeUnknown("[unk] flight [unk]"), "[unk] flight [unk]");
    EXPECT_EQ(app::withoutEdgeUnknown("[unk] 1"), "[unk] 1");
    EXPECT_EQ(app::withoutEdgeUnknown("[unk]"), "[unk]");
    EXPECT_EQ(app::withoutEdgeUnknown("[unk] [unk]"), "[unk] [unk]");
    EXPECT_EQ(app::withoutEdgeUnknown(""), "");
}

TEST_F(VoiceControlSpanishTest, AModelWithoutPhrasesIsNotAskedForAnything) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Tren arriba.")}, {});
    EXPECT_EQ(recognizer.grammars.count("en"), 0u);  // no English phrase, so no English global words either
    EXPECT_EQ(recognizer.grammars.at("es").front(), "tren arriba");
}

TEST_F(VoiceControlSpanishTest, AResultCountsForTheLanguageOfTheModelThatHeardIt) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Up and off.", "en")}, {});
    recognizer.hear("up and off", 0.9, "en");
    recognizer.hear("up and off", 0.9, "es");  // the Spanish model does not know this phrase of its own
    recognizer.hear("repite", 0.9, "es");
    recognizer.hear("say again", 0.9, "en");
    const auto heard = control.poll();
    ASSERT_EQ(heard.size(), 4u);
    EXPECT_EQ(heard[0].outcome, Outcome::Primary);
    EXPECT_EQ(heard[1].outcome, Outcome::Unknown);
    EXPECT_EQ(heard[2].outcome, Outcome::NoAction);
    EXPECT_EQ(heard[3].outcome, Outcome::NoAction);
}

TEST_F(VoiceControlSpanishTest, AWordTheModelDoesNotKnowIsAskedForAsTheWordItKnows) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Flaps cinco.")}, {});
    // the Spanish model has no "flaps": it would drop the word and the phrase would be "cinco"
    EXPECT_EQ(recognizer.grammars.at("es").front(), "flap cinco");
    EXPECT_EQ(control.status().say, (std::vector<std::string>{"flaps cinco"}));
    recognizer.hear("flap cinco", 0.9, "es");
    const auto heard = control.poll();
    ASSERT_EQ(heard.size(), 1u);
    EXPECT_EQ(heard[0].outcome, Outcome::Primary);
    EXPECT_EQ(heard[0].text, "flaps cinco");  // the phrase as the code knows it
}

TEST_F(VoiceControlSpanishTest, TheSpanishModelOftenDropsWordsSoPartOfTheOnlyPhraseThatFitsIsAccepted) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Arrancamos el motor dos.")}, {});
    control.setBriefingPhrases({app::RecognizedPhrase("preparado para el briefing de salida"),
                                app::RecognizedPhrase("preparado para el briefing de aproximación")});
    recognizer.hear("arrancamos motor dos", 0.9, "es");           // "el" lost
    recognizer.hear("preparado de salida", 0.9, "es");            // half of the words, only one phrase fits
    recognizer.hear("preparado para el briefing", 0.9, "es");     // both briefings fit: not understood
    recognizer.hear("motor", 0.9, "es");                          // one word is not enough
    recognizer.hear("arrancamos motor tres", 0.9, "es");          // not part of any phrase
    const auto heard = control.poll();
    ASSERT_EQ(heard.size(), 5u);
    EXPECT_EQ(heard[0].outcome, Outcome::Primary);
    EXPECT_EQ(heard[0].text, "arrancamos el motor dos");
    EXPECT_EQ(heard[1].outcome, Outcome::BriefingStart);
    EXPECT_EQ(heard[1].text, "preparado para el briefing de salida");
    EXPECT_EQ(heard[2].outcome, Outcome::Unknown);
    EXPECT_EQ(heard[3].outcome, Outcome::Unknown);
    EXPECT_EQ(heard[4].outcome, Outcome::Unknown);
}

TEST_F(VoiceControlSpanishTest, EnglishIsJudgedExactlyAsBefore) {
    control.setPrimaryPhrases({app::RecognizedPhrase("Closed and locked.", "en")}, {});
    recognizer.hear("closed locked", 0.9, "en");  // the English model is not forgiven words
    const auto heard = control.poll();
    ASSERT_EQ(heard.size(), 1u);
    EXPECT_EQ(heard[0].outcome, Outcome::Unknown);
}

TEST_F(VoiceControlSpanishTest, APhraseNoModelCanHearIsShownButNotInTheGrammar) {
    app::RecognizedPhrase mixed("heading dos siete cero altimeter uno cero uno tres", "es", false);
    control.setPrimaryPhrases({mixed, app::RecognizedPhrase("checked", "en")}, {});
    EXPECT_EQ(control.status().say,
              (std::vector<std::string>{"heading dos siete cero altimeter uno cero uno tres", "checked"}));
    EXPECT_EQ(recognizer.grammars.at("en").front(), "checked");
    for (const auto& phrase : recognizer.grammars.at("es")) {
        EXPECT_EQ(phrase.find("heading"), std::string::npos);
    }
}

TEST(SpeechText, KeepsTheAccentsOfSpanishAndDropsItsPunctuation) {
    EXPECT_EQ(app::normalizeSpeech("\xC2\xBFPreparado para el briefing de aproximaci\xC3\xB3n?"),
              "preparado para el briefing de aproximaci\xC3\xB3n");
    EXPECT_EQ(app::normalizeSpeech("\xC2\xA1\x41\x62ortar!"), "abortar");
    EXPECT_EQ(app::normalizeSpeech("Pues vamos al L\xC3\x8D\x4F."), "pues vamos al l\xC3\xAD\x6F");
    EXPECT_EQ(app::normalizeSpeech("\xC3\x91\x61nd\xC3\xBA"), "\xC3\xB1\x61nd\xC3\xBA");
}
