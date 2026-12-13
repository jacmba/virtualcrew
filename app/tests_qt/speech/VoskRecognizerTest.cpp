// Tests of the Vosk adapter with real audio: our own Piper recordings of the captain (voices/en/male and female).
// They need the engine and the model (scripts/fetch_vosk.ps1) and are skipped, with that message, when they are missing.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <random>

#include <QDir>
#include <QFileInfo>

#include "application/VoiceControl.h"
#include "application/voice/SpeechText.h"
#include "application/voice/SpokenAutoflightOrder.h"
#include "application/voice/VoiceTestGrammar.h"
#include "infrastructure/audio/QtVoicePlayer.h"
#include "infrastructure/speech/OfflineFeed.h"
#include "infrastructure/speech/PcmConverter.h"
#include "infrastructure/speech/VoskDecoder.h"
#include "infrastructure/speech/VoskRecognizer.h"

using namespace vc;
using vc::infra::PcmAudio;

namespace {

constexpr const char* kSkip = "Vosk or its model are not installed: run scripts/fetch_vosk.ps1";

/** The verdict of the application on a result of the engine: what VoiceControl accepts, before it matches the phrases */
bool accepted(const app::SpeechResult& result) {
    return !result.unknownWords && result.confidence >= app::VoiceControl::MIN_CONFIDENCE;
}

/**
 * The engine strings the words of the grammar together freely ("five", "the one"): only an exact phrase of the grammar
 * is something the crew acts on, as VoiceControl matches it
 */
bool triggers(const app::SpeechResult& result, const std::vector<std::string>& grammar) {
    return accepted(result) && std::find(grammar.begin(), grammar.end(), result.text) != grammar.end();
}

struct Recording {
    std::string voice;
    std::string id;
    std::string text;  // normalized text of the catalogue
    PcmAudio audio;
};

class VoskRecognizerTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        const infra::VoskLocations locations{{QStringLiteral(VC_VOSK_DEV_DIR)}, {QStringLiteral(VC_VOSK_MODELS_DEV_DIR)}};
        infra::VoskRecognizer probe(locations);
        modelPath_ = probe.modelPath("en");
        QString error;
        api_ = infra::VoskApi::load(locations.libraryDirs, &error);
        if (api_ == nullptr || modelPath_.isEmpty()) {
            return;
        }
        decoder_ = std::make_unique<infra::VoskDecoder>(api_);
        if (!decoder_->loadModel(modelPath_, &error)) {
            decoder_.reset();
        }
    }
    static void TearDownTestSuite() {
        decoder_.reset();
        api_.reset();
    }
    void SetUp() override {
        if (!decoder_) {
            GTEST_SKIP() << kSkip;
        }
    }

    static const infra::QtVoicePlayer& catalogue() {
        static const infra::QtVoicePlayer player(QStringLiteral(VC_VOICES_DIR));
        return player;
    }

    /** The recording of a phrase of the catalogue by one of the voices of the captain, if it exists */
    static std::optional<Recording> recording(const std::string& voice, const std::string& id) {
        const QString path = infra::QtVoicePlayer::filePath(QStringLiteral(VC_VOICES_DIR), "en", QString::fromStdString(voice),
                                                            QString::fromStdString(id));
        const auto text = catalogue().text(id);
        const auto audio = infra::readWav(path);
        if (!audio || !text) {
            return std::nullopt;
        }
        return Recording{voice, id, app::normalizeSpeech(*text), *audio};
    }

    /** The phrases of the live test grammar (`--listen`) */
    static std::vector<std::string> testGrammar() {
        std::vector<std::string> phrases;
        for (const auto& id : app::testGrammarPhraseIds()) {
            if (const auto text = catalogue().text(id)) {
                phrases.push_back(app::normalizeSpeech(*text));
            }
        }
        for (const auto& text : app::testGrammarExtraPhrases()) {
            phrases.push_back(app::normalizeSpeech(text));
        }
        for (const auto& phrase : app::globalVoicePhrases()) {
            phrases.push_back(phrase);
        }
        return phrases;
    }

    static std::string joined(const std::vector<app::SpeechResult>& results) {
        std::string text;
        for (const auto& result : results) {
            text += (text.empty() ? "" : " | ") + result.text;
        }
        return text;
    }

    static std::shared_ptr<infra::VoskApi> api_;
    static QString modelPath_;
    static std::unique_ptr<infra::VoskDecoder> decoder_;
};

std::shared_ptr<infra::VoskApi> VoskRecognizerTest::api_;
QString VoskRecognizerTest::modelPath_;
std::unique_ptr<infra::VoskDecoder> VoskRecognizerTest::decoder_;

PcmAudio noise(double seconds, double amplitude, int rate = 16000) {
    std::mt19937 random(12345);
    std::normal_distribution<double> gauss(0.0, amplitude);
    PcmAudio audio;
    audio.sampleRate = rate;
    for (int i = 0; i < static_cast<int>(seconds * rate); ++i) {
        audio.samples.push_back(static_cast<std::int16_t>(std::clamp(gauss(random), -32768.0, 32767.0)));
    }
    return audio;
}

struct Stats {
    int total = 0;
    int correct = 0;
    std::vector<double> delaysMs;
    std::vector<double> decodeMs;
    double decodeSeconds = 0.0;
    double audioSeconds = 0.0;
    std::vector<std::string> misses;

    static double mean(const std::vector<double>& v) {
        double sum = 0.0;
        for (const double x : v) sum += x;
        return v.empty() ? 0.0 : sum / static_cast<double>(v.size());
    }
    static double maximum(const std::vector<double>& v) { return v.empty() ? 0.0 : *std::max_element(v.begin(), v.end()); }
};

}  // namespace

// --- no model needed -------------------------------------------------------------------------------------------------

TEST(Resampler, KeepsTheFrequencyAndTheLevelOfATone) {
    constexpr double PI = 3.14159265358979323846;
    PcmAudio tone;
    tone.sampleRate = 22050;
    for (int i = 0; i < 22050; ++i) {
        tone.samples.push_back(static_cast<std::int16_t>(10000.0 * std::sin(2.0 * PI * 1000.0 * i / 22050.0)));
    }
    const auto out = infra::resampled(tone, 16000);
    EXPECT_EQ(out.sampleRate, 16000);
    EXPECT_NEAR(static_cast<double>(out.samples.size()), 16000.0, 40.0);

    int crossings = 0;
    std::int16_t peak = 0;
    for (std::size_t i = 100; i + 100 < out.samples.size(); ++i) {
        crossings += (out.samples[i - 1] < 0) != (out.samples[i] < 0) ? 1 : 0;
        peak = std::max<std::int16_t>(peak, static_cast<std::int16_t>(std::abs(out.samples[i])));
    }
    EXPECT_NEAR(crossings / 2.0, 1000.0, 15.0);  // 1000 Hz for about one second
    EXPECT_NEAR(static_cast<double>(peak), 10000.0, 500.0);
}

TEST(Resampler, StreamingGivesTheSameAsOneChunk) {
    PcmAudio audio = noise(1.0, 3000.0, 48000);
    const auto whole = infra::resampled(audio, 16000);
    infra::Resampler streaming(48000, 16000);
    std::vector<std::int16_t> pieces;
    for (std::size_t at = 0; at < audio.samples.size(); at += 777) {
        const auto out = streaming.process(audio.samples.data() + at, std::min<std::size_t>(777, audio.samples.size() - at));
        pieces.insert(pieces.end(), out.begin(), out.end());
    }
    const auto tail = streaming.flush();
    pieces.insert(pieces.end(), tail.begin(), tail.end());
    ASSERT_EQ(pieces.size(), whole.samples.size());
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        ASSERT_EQ(pieces[i], whole.samples[i]) << "sample " << i;
    }
}

TEST(WavReader, ReadsTheRecordingsOfTheCaptain) {
    QString error;
    const auto audio = infra::readWav(
        infra::QtVoicePlayer::filePath(QStringLiteral(VC_VOICES_DIR), "en", "male", "gearUp"), &error);
    ASSERT_TRUE(audio.has_value()) << error.toStdString();
    EXPECT_EQ(audio->sampleRate, 22050);
    EXPECT_GT(audio->seconds(), 0.2);
    EXPECT_LT(audio->seconds(), 3.0);
    EXPECT_FALSE(infra::readWav(QStringLiteral("does-not-exist.wav")).has_value());
}

TEST(VoskResultParsing, TheUnknownWordsAtTheEndsAreNotPartOfWhatWasSaid) {
    // the result of the flight of 2026-12-12 at the flight control check (confidence of the "[unk]" is 0.2)
    const char* json =
        R"({"result":[{"conf":0.2,"end":0.5,"start":0.2,"word":"[unk]"},{"conf":1.0,"end":0.9,"start":0.5,"word":"flight"},)"
        R"({"conf":0.8,"end":1.2,"start":0.9,"word":"control"},{"conf":0.9,"end":1.5,"start":1.2,"word":"check"},)"
        R"({"conf":0.1,"end":1.7,"start":1.5,"word":"[unk]"}],"text":"[unk] flight control check [unk]"})";
    const auto result = infra::VoskDecoder::parseResult(json, 2.0);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->text, "flight control check");
    EXPECT_FALSE(result->unknownWords);
    EXPECT_NEAR(result->confidence, 0.9, 1e-9);  // the average of the three words of the phrase
    EXPECT_EQ(result->endpointDelayMs, 300);

    // an "[unk]" inside, a single word between two, or nothing else: still unknown words
    for (const char* text : {"before [unk] checklist", "[unk] flight [unk]", "[unk] [unk]", "[unk]"}) {
        const std::string json2 = std::string(R"({"result":[],"text":")") + text + R"("})";
        const auto other = infra::VoskDecoder::parseResult(json2.c_str(), 2.0);
        ASSERT_TRUE(other.has_value());
        EXPECT_EQ(other->text, text);
        EXPECT_TRUE(other->unknownWords) << text;
    }
}

TEST(VoskRecognizerAvailability, ReportsWhyItIsNotAvailable) {
    infra::VoskRecognizer none({{QStringLiteral("no-such-folder")}, {QStringLiteral("no-such-models")}});
    EXPECT_FALSE(none.available());
    EXPECT_FALSE(none.unavailableReason().empty());
    EXPECT_FALSE(none.running());
    none.start("");  // nothing happens
    EXPECT_FALSE(none.running());
    EXPECT_TRUE(none.takeResults().empty());
}

// --- with the engine and the model -----------------------------------------------------------------------------------

TEST_F(VoskRecognizerTest, ThePhrasesOfTheCaptainAreRecognizedWithTheFullTestGrammar) {
    const auto grammar = testGrammar();
    decoder_->setGrammar(grammar);

    Stats stats;
    for (const char* voice : {"male", "female"}) {
        for (const auto& id : app::testGrammarPhraseIds()) {
            const auto rec = recording(voice, id);
            if (!rec) {
                continue;
            }
            const auto report = infra::feedOffline(*decoder_, rec->audio);
            ++stats.total;
            stats.audioSeconds += report.audioSeconds;
            stats.decodeSeconds += report.decodeSeconds;
            const bool ok = report.results.size() == 1 && report.results[0].text == rec->text && accepted(report.results[0]);
            stats.correct += ok ? 1 : 0;
            if (ok) {
                stats.delaysMs.push_back(report.results[0].endpointDelayMs);
                stats.decodeMs.push_back(report.results[0].decodeMs);
            } else {
                stats.misses.push_back(std::string(voice) + " " + id + ": expected \"" + rec->text + "\", got \"" +
                                       joined(report.results) + "\"");
            }
        }
    }
    ASSERT_GT(stats.total, 40);
    std::cout << "[speech] full test grammar (" << grammar.size() << " phrases): " << stats.correct << "/" << stats.total
              << " recognized and accepted = " << 100.0 * stats.correct / stats.total << " %\n";
    std::cout << "[speech]   end of speech to result: mean " << Stats::mean(stats.delaysMs) << " ms, max "
              << Stats::maximum(stats.delaysMs) << " ms; decoding of the closing chunk: mean " << Stats::mean(stats.decodeMs)
              << " ms, max " << Stats::maximum(stats.decodeMs) << " ms; real time factor "
              << stats.decodeSeconds / stats.audioSeconds << "\n";
    for (const auto& miss : stats.misses) {
        std::cout << "[speech]   miss: " << miss << "\n";
    }
    RecordProperty("full_grammar_accuracy_percent", static_cast<int>(100.0 * stats.correct / stats.total));
    EXPECT_GE(100.0 * stats.correct / stats.total, 90.0);
    EXPECT_LT(Stats::maximum(stats.decodeMs), 250.0);
}

/** The accuracy of the phrases of the captain with the grammar `grammar`: how many of the recordings come out right */
static void recognitionRate(infra::VoskDecoder& decoder, const std::vector<std::string>& grammar, int* correct, int* total,
                            std::vector<std::string>* misses) {
    decoder.setGrammar(grammar);
    for (const char* voice : {"male", "female"}) {
        for (const auto& id : app::testGrammarPhraseIds()) {
            const auto path = infra::QtVoicePlayer::filePath(QStringLiteral(VC_VOICES_DIR), "en", QString::fromStdString(voice),
                                                             QString::fromStdString(id));
            const auto audio = infra::readWav(path);
            const auto text = infra::QtVoicePlayer(QStringLiteral(VC_VOICES_DIR)).text(id);
            if (!audio || !text) {
                continue;
            }
            const auto expected = app::normalizeSpeech(*text);
            const auto report = infra::feedOffline(decoder, *audio);
            ++*total;
            const bool ok = report.results.size() == 1 && report.results[0].text == expected && accepted(report.results[0]);
            *correct += ok ? 1 : 0;
            if (!ok && misses != nullptr) {
                misses->push_back(std::string(voice) + " " + id + ": expected \"" + expected + "\"");
            }
        }
    }
}

TEST_F(VoskRecognizerTest, TheOrdersOfThePanelDoNotCostTheChecklistPhrasesTheirRecognition) {
    auto grammar = testGrammar();
    int baseCorrect = 0;
    int baseTotal = 0;
    recognitionRate(*decoder_, grammar, &baseCorrect, &baseTotal, nullptr);
    ASSERT_GT(baseTotal, 40);
    for (const auto& phrase : app::autoflightOrderPhrases("en")) {
        grammar.push_back(phrase);
    }
    for (const auto& phrase : app::autoflightModePhrases()) {
        grammar.push_back(phrase);
    }
    int correct = 0;
    int total = 0;
    std::vector<std::string> misses;
    recognitionRate(*decoder_, grammar, &correct, &total, &misses);
    std::cout << "[speech] test grammar alone: " << baseCorrect << "/" << baseTotal << "; with the autopilot orders ("
              << grammar.size() << " phrases): " << correct << "/" << total << "\n";
    for (const auto& miss : misses) {
        std::cout << "[speech]   miss: " << miss << "\n";
    }
    EXPECT_EQ(total, baseTotal);
    EXPECT_GE(correct, baseCorrect - 1);
}

TEST_F(VoskRecognizerTest, EachPhraseIsRecognizedWhenItIsTheOnlyOneThatCanBeSaid) {
    // what the application does: the grammar is the phrase of the primary action plus the global words
    Stats stats;
    for (const char* voice : {"male", "female"}) {
        for (const auto& id : app::testGrammarPhraseIds()) {
            const auto rec = recording(voice, id);
            if (!rec) {
                continue;
            }
            std::vector<std::string> grammar = {rec->text};
            grammar.insert(grammar.end(), app::globalVoicePhrases().begin(), app::globalVoicePhrases().end());
            decoder_->setGrammar(grammar);
            const auto report = infra::feedOffline(*decoder_, rec->audio);
            ++stats.total;
            const bool ok = report.results.size() == 1 && report.results[0].text == rec->text && accepted(report.results[0]);
            stats.correct += ok ? 1 : 0;
            if (ok) {
                stats.delaysMs.push_back(report.results[0].endpointDelayMs);
            } else {
                stats.misses.push_back(std::string(voice) + " " + id + ": got \"" + joined(report.results) + "\"");
            }
        }
    }
    ASSERT_GT(stats.total, 40);
    std::cout << "[speech] one phrase + global words: " << stats.correct << "/" << stats.total << " = "
              << 100.0 * stats.correct / stats.total << " %, end of speech to result mean " << Stats::mean(stats.delaysMs)
              << " ms\n";
    for (const auto& miss : stats.misses) {
        std::cout << "[speech]   miss: " << miss << "\n";
    }
    EXPECT_GE(100.0 * stats.correct / stats.total, 95.0);
}

TEST_F(VoskRecognizerTest, PhrasesOutsideTheGrammarAreRejected) {
    const auto grammar = testGrammar();
    decoder_->setGrammar(grammar);

    // phrases of the crew that the captain does not say now: callouts, challenges, numbers
    const std::vector<std::string> others = {"eightyKnots", "positiveRate", "thrustSet",   "v1",        "rotate",
                                             "oneThousand", "clFuel",        "clPacks",     "clAutobrake", "sixtyKnots",
                                             "speedbrakesUp", "pleaseCheck", "numFive",     "alphaB",    "brRunway",
                                             "reversersNormal", "checkSpeed", "foThanks"};
    int total = 0;
    int rejected = 0;
    std::vector<std::string> leaks;
    for (const char* voice : {"male", "female"}) {
        for (const auto& id : others) {
            const auto rec = recording(voice, id);
            if (!rec) {
                continue;
            }
            const auto report = infra::feedOffline(*decoder_, rec->audio);
            ++total;
            const bool leak = std::any_of(report.results.begin(), report.results.end(),
                                          [&grammar](const auto& result) { return triggers(result, grammar); });
            rejected += leak ? 0 : 1;
            if (leak) {
                leaks.push_back(std::string(voice) + " \"" + rec->text + "\" understood as \"" + joined(report.results) + "\"");
            }
        }
    }
    ASSERT_GT(total, 20);
    std::cout << "[speech] phrases outside the grammar rejected: " << rejected << "/" << total << " = "
              << 100.0 * rejected / total << " %\n";
    for (const auto& leak : leaks) {
        std::cout << "[speech]   accepted by mistake: " << leak << "\n";
    }
    RecordProperty("outside_grammar_rejected_percent", static_cast<int>(100.0 * rejected / total));
    EXPECT_GE(100.0 * rejected / total, 85.0);
}

TEST_F(VoskRecognizerTest, AWrongPhraseIsRejectedWhenTheGrammarIsTheOnePhraseOfTheMoment) {
    // the case that matters in a flight: only "gear up" can be said; the captain says something else
    const std::vector<std::string> grammar = {"gear up", "say again", "stand by"};
    decoder_->setGrammar(grammar);
    int total = 0;
    int rejected = 0;
    std::vector<std::string> leaks;
    for (const char* voice : {"male", "female"}) {
        for (const auto& id : {"flapsFive", "flapsUp", "startEngineTwo", "clearLeft", "respSet", "descentChecklist",
                               "eightyKnots", "positiveRate", "taxiLightsOff", "reject"}) {
            const auto rec = recording(voice, id);
            if (!rec) {
                continue;
            }
            const auto report = infra::feedOffline(*decoder_, rec->audio);
            ++total;
            const bool leak = std::any_of(report.results.begin(), report.results.end(),
                                          [&grammar](const auto& result) { return triggers(result, grammar); });
            rejected += leak ? 0 : 1;
            if (leak) {
                leaks.push_back(std::string(voice) + " \"" + rec->text + "\" understood as \"" + joined(report.results) + "\"");
            }
        }
    }
    ASSERT_GT(total, 15);
    std::cout << "[speech] wrong phrase against the single phrase \"gear up\": rejected " << rejected << "/" << total << " = "
              << 100.0 * rejected / total << " %\n";
    for (const auto& leak : leaks) {
        std::cout << "[speech]   accepted by mistake: " << leak << "\n";
    }
    RecordProperty("wrong_phrase_rejected_percent", static_cast<int>(100.0 * rejected / total));
    EXPECT_GE(100.0 * rejected / total, 70.0);
}

TEST_F(VoskRecognizerTest, SilenceAndNoiseGiveNothing) {
    const auto grammar = testGrammar();
    decoder_->setGrammar(grammar);
    PcmAudio silence;
    silence.sampleRate = 16000;
    silence.samples.assign(16000 * 5, 0);
    const auto quiet = infra::feedOffline(*decoder_, silence);
    EXPECT_TRUE(quiet.results.empty()) << joined(quiet.results);

    int falseAlarms = 0;
    int runs = 0;
    for (const double level : {30.0, 200.0, 1000.0, 4000.0}) {
        const auto report = infra::feedOffline(*decoder_, noise(4.0, level));
        ++runs;
        falseAlarms += std::any_of(report.results.begin(), report.results.end(),
                                   [&grammar](const auto& result) { return triggers(result, grammar); })
                           ? 1
                           : 0;
        std::cout << "[speech] white noise, sigma " << level << ": " << (report.results.empty() ? "nothing" : joined(report.results))
                  << "\n";
    }
    EXPECT_EQ(falseAlarms, 0);
    EXPECT_EQ(runs, 4);
}

TEST_F(VoskRecognizerTest, TheGrammarCanChangeBetweenUtterances) {
    const auto gearUp = recording("male", "gearUp");
    const auto flaps = recording("female", "flapsFive");
    ASSERT_TRUE(gearUp && flaps);

    decoder_->setGrammar({gearUp->text, "say again"});
    auto report = infra::feedOffline(*decoder_, gearUp->audio);
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].text, "gear up");

    decoder_->setGrammar({flaps->text, "say again"});  // the primary action moved on
    report = infra::feedOffline(*decoder_, flaps->audio);
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].text, "flaps five");

    report = infra::feedOffline(*decoder_, gearUp->audio);  // no longer in the grammar
    const std::vector<std::string> grammar = {flaps->text, "say again"};
    EXPECT_FALSE(std::any_of(report.results.begin(), report.results.end(),
                             [&grammar](const auto& result) { return triggers(result, grammar); }))
        << joined(report.results);
}

TEST_F(VoskRecognizerTest, TheGrammarCanChangeInTheMiddleOfAnUtterance) {
    // the checklist moves to the next item while the microphone hears something (the first officer through the
    // speakers): the new grammar must not crash the library, and the next phrase is recognized with it
    const auto gearUp = recording("male", "gearUp");
    const auto flaps = recording("female", "flapsFive");
    ASSERT_TRUE(gearUp && flaps);

    decoder_->setGrammar({gearUp->text, "say again"});
    const auto pcm = infra::resampled(gearUp->audio, infra::VoskDecoder::SAMPLE_RATE);
    decoder_->reset();
    decoder_->accept(pcm.samples.data(), pcm.samples.size() / 2);  // half of a phrase: the recognizer is decoding
    decoder_->setGrammar({flaps->text, "checked", "say again"});
    decoder_->setGrammar({flaps->text, "say again"});
    const auto report = infra::feedOffline(*decoder_, flaps->audio);
    ASSERT_EQ(report.results.size(), 1u) << joined(report.results);
    EXPECT_EQ(report.results[0].text, "flaps five");
}

TEST_F(VoskRecognizerTest, ResettingForgetsTheUtteranceInProgress) {
    // the soft mute resets the decoder: what was said before is not recognized afterwards
    decoder_->setGrammar(testGrammar());
    const auto rec = recording("male", "beforeStartChecklist");
    ASSERT_TRUE(rec);
    const PcmAudio pcm = infra::resampled(rec->audio, 16000);
    const std::size_t half = pcm.samples.size() / 2;
    decoder_->reset();
    EXPECT_FALSE(decoder_->accept(pcm.samples.data(), half).has_value());
    const auto begin = std::chrono::steady_clock::now();
    decoder_->reset();
    const auto resetMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
    std::cout << "[speech] reset (a new recognizer on the shared model): " << resetMs << " ms\n";
    std::vector<std::int16_t> silence(16000 * 2, 0);
    std::optional<app::SpeechResult> result;
    for (std::size_t at = 0; at < silence.size() && !result; at += 1600) {
        result = decoder_->accept(silence.data() + at, 1600);
    }
    EXPECT_FALSE(result.has_value()) << (result ? result->text : "");
}

TEST_F(VoskRecognizerTest, AFileAtAnotherSampleRateWorksAsWell) {
    decoder_->setGrammar(testGrammar());
    const auto rec = recording("female", "gearUp");
    ASSERT_TRUE(rec);
    // up to 48 kHz and back to what a microphone delivers: the conversion must not hurt the recognition
    const PcmAudio at48 = infra::resampled(rec->audio, 48000);
    const auto report = infra::feedOffline(*decoder_, at48);
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].text, "gear up");
}

namespace {

/** The two models (English and Spanish) listening together: the Spanish voice pack, see MultiDecoder */
class MultiDecoderTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        const infra::VoskLocations locations{{QStringLiteral(VC_VOSK_DEV_DIR)}, {QStringLiteral(VC_VOSK_MODELS_DEV_DIR)}};
        infra::VoskRecognizer probe(locations);
        QString error;
        api_ = infra::VoskApi::load(locations.libraryDirs, &error);
        if (api_ == nullptr) {
            return;
        }
        auto decoder = std::make_unique<infra::MultiDecoder>(api_);
        for (const char* language : {"en", "es"}) {
            const QString path = probe.modelPath(language);
            if (path.isEmpty() || !decoder->addModel(language, path, &error)) {
                return;
            }
        }
        decoder_ = std::move(decoder);
    }
    static void TearDownTestSuite() {
        decoder_.reset();
        api_.reset();
    }
    void SetUp() override {
        if (!decoder_) {
            GTEST_SKIP() << "The English and Spanish models are not installed: run scripts/fetch_vosk.ps1";
        }
        decoder_->reset();
    }

    /** What the captain hears of a recording of the Spanish pack, after a second of silence like a live microphone */
    static std::vector<app::SpeechResult> hear(const std::string& relativePath) {
        const QString path = QDir(QStringLiteral(VC_VOICES_DIR)).filePath(QString::fromStdString(relativePath));
        const auto audio = QFileInfo::exists(path) ? infra::readWav(path) : std::nullopt;
        if (!audio) {
            return {};
        }
        // the grammars of a checklist item said in English and a briefing phrase said in Spanish, as the session gives them
        decoder_->setGrammars({{"en", {"up and off", "gear up", "checked"}},
                               {"es", {"arrancamos el motor dos", "arrancamos el motor uno", "repite"}}});
        return infra::feedOffline(*decoder_, *audio, 1000).results;
    }

    static std::shared_ptr<infra::VoskApi> api_;
    static std::unique_ptr<infra::MultiDecoder> decoder_;
};

std::shared_ptr<infra::VoskApi> MultiDecoderTest::api_;
std::unique_ptr<infra::MultiDecoder> MultiDecoderTest::decoder_;

}  // namespace

TEST_F(MultiDecoderTest, ASpanishPhraseIsHeardByTheSpanishModel) {
    const auto results = hear("es/male/vcrew_male_start_engine_two.wav");
    if (results.empty() && !QFileInfo::exists(QDir(QStringLiteral(VC_VOICES_DIR)).filePath("es/male/vcrew_male_start_engine_two.wav"))) {
        GTEST_SKIP() << "The Spanish recordings are not generated";
    }
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].text, "arrancamos el motor dos");
    EXPECT_EQ(results[0].language, "es");
    EXPECT_TRUE(accepted(results[0]));
}

TEST_F(MultiDecoderTest, EnglishSaidWithASpanishAccentIsHeardByTheEnglishModel) {
    const auto results = hear("es/female/vcrew_female_resp_up_and_off.wav");
    if (results.empty() && !QFileInfo::exists(QDir(QStringLiteral(VC_VOICES_DIR)).filePath("es/female/vcrew_female_resp_up_and_off.wav"))) {
        GTEST_SKIP() << "The Spanish recordings are not generated";
    }
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].text, "up and off");
    EXPECT_EQ(results[0].language, "en");
    EXPECT_TRUE(accepted(results[0]));
}
