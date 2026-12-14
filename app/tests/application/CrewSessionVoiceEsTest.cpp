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

bool contains(const std::vector<std::string>& phrases, const std::string& phrase) {
    return std::find(phrases.begin(), phrases.end(), phrase) != phrases.end();
}

bool logHas(const app::CrewStatusView& status, const std::string& text) {
    return std::any_of(status.log.begin(), status.log.end(),
                       [&](const app::LogEntry& entry) { return entry.text.find(text) != std::string::npos; });
}

/**
 * The Spanish voice pack in the voice recognition mode, the 737 cold on the ramp. The catalogue texts are the ones of
 * voices/es/phrases.json (the checklists are English with a Spanish accent: "recognize": "en").
 */
class CrewSessionVoiceEsTest : public ::testing::Test {
protected:
    CrewSessionVoiceEsTest() {
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.operationMode = app::OperationMode::VoiceRecognition;
        settings.stored.voiceLanguage = "es";
        voices.texts = {{"beforeStartChecklist", "Before start checklist."},
                        {"clFlightDeckDoor", "Flight deck door?"},
                        {"respClosedAndLocked", "Closed and locked."},
                        {"clFuel", "Fuel?"},
                        {"kilograms", "kilos,"},
                        {"pumpsOn", "pumps on."},
                        {"numZero", "Cero"},
                        {"numOne", "Uno"},
                        {"numTwo", "Dos"},
                        {"numThree", "Tres"},
                        {"numFour", "Cuatro"},
                        {"numFive", "Cinco"},
                        {"numSix", "Seis"},
                        {"numSeven", "Siete"},
                        {"numEight", "Ocho"},
                        {"numNine", "Nueve"},
                        {"numThousand", "mil"},
                        {"numHundreds4", "Cuatrocientos"},
                        {"clAltimeters", "Altimeters?"},
                        {"heading", "Heading"},
                        {"altimeter", "altimeter"},
                        {"respChecked", "Checked."}};
        for (const char* english : {"beforeStartChecklist", "clFlightDeckDoor", "respClosedAndLocked", "clFuel",
                                    "pumpsOn", "clAltimeters", "respChecked", "heading", "altimeter"}) {
            voices.recognize[english] = "en";
        }
        registry.add(std::make_unique<b38m::B38mModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        session->attachVoiceRecognition(&recognizer, &softMute, &log);

        simulator.identity = app::AircraftIdentity{"B38M", "BOEING", "Boeing 737 MAX 8"};
        simulator.set(var::OnGround, 1);
        simulator.set(var::ParkingBrake, 1);
        simulator.set(var::FuelQuantity, 12400);
        simulator.set(var::Qnh, 1013);
        simulator.set(var::Heading, 270);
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

    /** The captain says it once the cockpit is quiet, as heard by the model of `language` */
    void say(const std::string& text, const std::string& language = "es") {
        tickUntilQuiet();
        recognizer.hear(text, 1.0, language);
        tick();
        tick();
    }

    /** The takeoff briefing done (on the screen) and the preflight over: the before start checklist is offered */
    void reachBeforeStart() {
        session->performBriefing(domain::BriefingKind::Takeoff,
                                 domain::BriefingValues{{"runway", "27L"}, {"flaps", "5"}, {"packs", "OFF"}});
        for (int i = 0; i < 4000 && session->status().phase != domain::FlightPhase::BeforeStart; ++i) {
            if (!session->status().preflightAccelerated && session->status().flowName.empty()) {
                session->togglePreflightAcceleration();
            }
            tick(1000);
        }
        ASSERT_EQ(session->status().phase, domain::FlightPhase::BeforeStart);
        tickUntilQuiet();
    }

    /** The checklist runs until the item with this challenge awaits its response */
    void startBeforeStartChecklist() {
        reachBeforeStart();
        if (::testing::Test::HasFatalFailure()) {
            return;
        }
        say("before start checklist", "en");
        tickUntilQuiet();
        ASSERT_EQ(session->status().checklistStep, domain::ChecklistStep::AwaitingResponse);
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

TEST_F(CrewSessionVoiceEsTest, TheBriefingIsAskedForInSpanishAndTheEnglishModelHasNothingToListenForYet) {
    EXPECT_EQ(recognizer.language, "es");
    // the departure briefing is asked for in Spanish, with the global words of the Spanish voice
    EXPECT_TRUE(contains(recognizer.grammars.at("es"), "preparado para el briefing de salida"));
    EXPECT_TRUE(contains(recognizer.grammars.at("es"), "repite"));
    // no checklist is to be said in English now: that model only listens for the autopilot modes (orders by voice)
    if (recognizer.grammars.contains("en")) {
        EXPECT_FALSE(contains(recognizer.grammars.at("en"), "before start checklist"));
        EXPECT_FALSE(contains(recognizer.grammars.at("en"), "checked"));
        EXPECT_TRUE(contains(recognizer.grammars.at("en"), "level change"));
    }
}

TEST_F(CrewSessionVoiceEsTest, TheChecklistRequestIsListenedForByTheEnglishModel) {
    reachBeforeStart();
    ASSERT_EQ(recognizer.grammars.count("en"), 1u);
    EXPECT_TRUE(contains(recognizer.grammars.at("en"), "before start checklist"));
    EXPECT_FALSE(contains(recognizer.grammars.at("es"), "before start checklist"));
    EXPECT_EQ(session->status().voice.say, (std::vector<std::string>{"before start checklist"}));
}

TEST_F(CrewSessionVoiceEsTest, TheFirstOfficerAnswersTheDoorAndTheCaptainIsAskedForTheFuel) {
    startBeforeStartChecklist();
    // the flight deck door is the response of the first officer: the first item the captain answers is the fuel
    EXPECT_EQ(session->status().checklistItem, "Fuel ... ___ KGS, pumps ON");
    EXPECT_FALSE(contains(recognizer.grammars.at("en"), "closed and locked"));
}

TEST_F(CrewSessionVoiceEsTest, CheckedIsEnglishAndMovesTheChecklistOn) {
    startBeforeStartChecklist();
    EXPECT_TRUE(contains(recognizer.grammars.at("en"), "checked"));
    const auto item = session->status().checklistItem;

    say("checked", "en");
    tick(100);
    EXPECT_NE(session->status().checklistItem, item);
}

TEST_F(CrewSessionVoiceEsTest, TheNumbersOfAResponseAreSpanishAndRecognizedBySpanish) {
    startBeforeStartChecklist();  // the door is answered by the first officer: the fuel is the first item for the captain
    ASSERT_EQ(session->status().checklistStep, domain::ChecklistStep::AwaitingResponse);
    // the hint shows what the crew says: Spanish numbers, English "pumps on"
    EXPECT_EQ(session->status().voice.say,
              (std::vector<std::string>{"uno dos mil cuatrocientos kilos pumps on", "checked"}));
    const auto& spanish = recognizer.grammars.at("es");
    // the whole response is recognized in the language of its numbers, with "pumps" as the Spanish model knows it
    EXPECT_TRUE(contains(spanish, "uno dos mil cuatrocientos kilos pump on"));
    EXPECT_TRUE(contains(spanish, "uno dos mil cuatrocientos kilos"));
    EXPECT_TRUE(contains(spanish, "uno dos mil cuatrocientos"));
    EXPECT_FALSE(contains(spanish, "one two thousand four hundred"));
    // "pumps on" alone and "checked" are English
    EXPECT_TRUE(contains(recognizer.grammars.at("en"), "pumps on"));
    EXPECT_TRUE(contains(recognizer.grammars.at("en"), "checked"));
    const auto item = session->status().checklistItem;

    say("uno dos mil cuatrocientos kilos pump on");
    tick(100);
    EXPECT_NE(session->status().checklistItem, item);
}

TEST_F(CrewSessionVoiceEsTest, TheAltimeterIsSaidInSpanishDigits) {
    startBeforeStartChecklist();
    say("checked", "en");  // the fuel (the first officer answers the pressurization himself)
    tickUntilQuiet();
    ASSERT_NE(std::find(session->status().voice.say.begin(), session->status().voice.say.end(), "checked"),
              session->status().voice.say.end());
    // the flight instruments: "heading two seven zero, altimeter one zero one three" mixes words the Spanish model
    // does not hear ("heading", "altimeter") with numbers: shown, and the numbers alone are in the grammar
    EXPECT_EQ(session->status().voice.say.front(), "heading dos siete cero altimeter uno cero uno tres");
    const auto& spanish = recognizer.grammars.at("es");
    EXPECT_FALSE(contains(spanish, "heading dos siete cero altimeter uno cero uno tres"));
    EXPECT_TRUE(contains(spanish, "dos siete cero uno cero uno tres"));
}

TEST_F(CrewSessionVoiceEsTest, RepiteAndEsperaAreGlobalWordsThatDoNothing) {
    say("repite");
    say("espera");
    say("un momento");
    say("say again", "en");  // the English model does not listen now: nothing to understand
    EXPECT_TRUE(logHas(session->status(), "accepted, no action now") || log.contains("accepted, no action now"));
    EXPECT_TRUE(session->status().checklistName.empty());
}

TEST_F(CrewSessionVoiceEsTest, TheSpokenBriefingRunsInSpanishFromTheStartToTheClosingPhrase) {
    ASSERT_TRUE(session->status().takeoffBriefingAvailable);
    EXPECT_FALSE(contains(recognizer.grammars.at("es"), "preparado para el briefing de aproximación"));

    say("preparado para el briefing de salida");
    tickUntilQuiet();
    EXPECT_TRUE(recognizer.dictation);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::Dictating);
    EXPECT_EQ(session->status().voice.briefingName, "departure");
    EXPECT_TRUE(logHas(session->status(), "say \"alguna pregunta\" to finish"));

    say("pista en uso dos siete izquierda flaps cinco");
    say("ascenso inicial cinco mil pies qnh mil trece");
    EXPECT_TRUE(recognizer.dictation);
    say("alguna pregunta");
    EXPECT_FALSE(recognizer.dictation);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::AwaitingCompletion);
    EXPECT_TRUE(logHas(session->status(), "runway 27L"));
    EXPECT_TRUE(logHas(session->status(), "initialAltitude 5000"));
    tickUntilQuiet();
    EXPECT_EQ(session->status().voice.say, (std::vector<std::string>{"briefing de salida completado"}));
    EXPECT_TRUE(contains(recognizer.grammars.at("es"), "briefing de salida completo"));

    say("briefing de salida completado");
    tickUntilQuiet();
    EXPECT_TRUE(session->status().takeoffBriefingDone);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
}

TEST_F(CrewSessionVoiceEsTest, TheDepartureBriefingIsAlsoCalledBriefingDeDespegue) {
    EXPECT_TRUE(contains(recognizer.grammars.at("es"), "preparado para el briefing de despegue"));
    EXPECT_TRUE(contains(recognizer.grammars.at("es"), "listo para el briefing de despegue"));
    say("preparado para el briefing de despegue");
    tickUntilQuiet();
    ASSERT_TRUE(recognizer.dictation);
    EXPECT_EQ(session->status().voice.briefingName, "departure");
    say("pista en uso dos siete izquierda eso es todo");
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::AwaitingCompletion);
    tickUntilQuiet();
    // the crew shows the first name, both are closed
    EXPECT_EQ(session->status().voice.say, (std::vector<std::string>{"briefing de salida completado"}));
    for (const char* closing : {"briefing de despegue completado", "briefing de despegue completo"}) {
        EXPECT_TRUE(contains(recognizer.grammars.at("es"), closing)) << closing;
    }
    say("briefing de despegue completado");
    tickUntilQuiet();
    EXPECT_TRUE(session->status().takeoffBriefingDone);
}

TEST_F(CrewSessionVoiceEsTest, TheCaptainCancelsTheBriefingAloudInSpanish) {
    say("preparado para el briefing de salida");
    tickUntilQuiet();
    ASSERT_TRUE(recognizer.dictation);
    say("pista en uso dos siete izquierda");
    say("cancela el briefing");
    EXPECT_FALSE(recognizer.dictation);
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::None);
    EXPECT_TRUE(logHas(session->status(), "Briefing cancelled"));
    EXPECT_FALSE(session->status().takeoffBriefingDone);
}

TEST_F(CrewSessionVoiceEsTest, TheShortFormOfTheBriefingEndIsAlsoUnderstood) {
    say("listo para el briefing de salida");
    tickUntilQuiet();
    ASSERT_TRUE(recognizer.dictation);
    say("pista en uso dos siete izquierda eso es todo");
    EXPECT_EQ(session->status().voice.briefingStage, app::VoiceStatus::BriefingStage::AwaitingCompletion);
}
