// Regression tests of the silent recognizer of 0.7.0: the real engine (Vosk, English and Spanish models) with the grammar the
// application builds when it listens for the orders of the autopilot panel (checklist words, the global words, the orders
// and the modes: some thousands of phrases), listening to Piper recordings (app/tests_qt/speech/data: 16 kHz mono).
//
//  - FullGrammarTest: the models with that grammar, no application around them;
//  - VoicePathTest: the whole path of the application, session -> VoiceControl -> the real recognizer thread -> session,
//    with the recordings pushed into the recognizer in place of the microphone.
//
// They need the engine and the models (scripts/fetch_vosk.ps1) and are skipped, with that message, without them.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <random>

#include <QAudioFormat>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QMutex>
#include <QThread>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/b38m/B38mVariables.h"
#include "application/CrewSession.h"
#include "application/ports/SpeechRecognizerPort.h"
#include "application/voice/SpeechText.h"
#include "application/voice/SpeechWords.h"
#include "application/voice/SpokenAutoflightOrder.h"
#include "fakes/Fakes.h"
#include "fakes/VoiceFakes.h"
#include "infrastructure/speech/MultiDecoder.h"
#include "infrastructure/speech/OfflineFeed.h"
#include "infrastructure/speech/PcmConverter.h"
#include "infrastructure/speech/VoskRecognizer.h"

using namespace vc;

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point begin) {
    return std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
}

void append(std::vector<std::string>& into, const std::vector<std::string>& phrases) {
    into.insert(into.end(), phrases.begin(), phrases.end());
}

/** The grammar of a voice language as the session gives it to the models when the orders are listened for */
app::GrammarByLanguage flightGrammar(const std::string& voice) {
    app::GrammarByLanguage grammar;
    auto& en = grammar["en"];
    append(en, {"before start checklist", "after takeoff checklist", "checked", "set", "on", "off", "gear up", "flaps one",
                "up and off", "reject"});
    append(en, app::globalVoicePhrases("en"));
    if (voice == "es") {
        auto& es = grammar["es"];
        append(es, {"despegue", "arrancamos el motor uno", "arrancamos el motor dos", "repite"});
        append(es, app::globalVoicePhrases("es"));
    }
    append(grammar[voice], app::autoflightOrderPhrases(voice, false));
    if (voice != "en") {
        append(grammar["en"], app::autoflightOrderPhrases("en", true));
    }
    append(grammar["en"], app::autoflightModePhrases());
    return grammar;
}

std::optional<infra::PcmAudio> wav(const char* name) {
    const QString path = QDir(QStringLiteral(VC_SPEECH_TEST_DATA)).filePath(QString::fromLatin1(name));
    return QFileInfo::exists(path) ? infra::readWav(path) : std::nullopt;
}

/** A recording with room noise before it and after it, as a live microphone gives it */
infra::PcmAudio noisy(const infra::PcmAudio& in, double noiseRms, int leadMs, int tailMs) {
    infra::PcmAudio out;
    out.sampleRate = 16000;
    std::mt19937 rng(7);
    std::normal_distribution<double> noise(0.0, std::max(noiseRms, 1e-9));
    const auto pcm = infra::resampled(in, 16000);
    const auto lead = static_cast<std::size_t>(16 * leadMs);
    const auto tail = static_cast<std::size_t>(16 * tailMs);
    out.samples.resize(lead + pcm.samples.size() + tail);
    for (std::size_t i = 0; i < out.samples.size(); ++i) {
        double v = noiseRms > 0.0 ? noise(rng) : 0.0;
        if (i >= lead && i < lead + pcm.samples.size()) {
            v += pcm.samples[i - lead];
        }
        out.samples[i] = static_cast<std::int16_t>(std::max(-32768.0, std::min(32767.0, v)));
    }
    return out;
}

struct Recording {
    const char* file;
    const char* voice;     // the voice language of the session
    const char* expected;  // what must come out
    const char* language;  // of the model that hears it
};

constexpr Recording RECORDINGS[] = {
    {"en_before_start_checklist.wav", "en", "before start checklist", "en"},
    {"en_checked.wav", "en", "checked", "en"},
    {"en_heading_270.wav", "en", "heading two seven zero", "en"},
    {"en_altitude_5000.wav", "en", "altitude five thousand", "en"},
    {"en_speed_250.wav", "en", "speed two five zero", "en"},
    {"en_lnav.wav", "en", "l nav", "en"},
    {"en_heading_270.wav", "es", "heading two seven zero", "en"},  // the Spanish voice listens in English for the modes
    {"en_before_start_checklist.wav", "es", "before start checklist", "en"},
    {"es_rumbo_270.wav", "es", "rumbo dos siete cero", "es"},
    {"es_altitud_5000.wav", "es", "altitud cinco mil", "es"},
    {"es_velocidad_250.wav", "es", "velocidad dos cinco cero", "es"},
    {"es_despegue.wav", "es", "despegue", "es"},
};

class FullGrammarTest : public ::testing::Test {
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
    }

    static std::shared_ptr<infra::VoskApi> api_;
    static std::unique_ptr<infra::MultiDecoder> decoder_;
};

std::shared_ptr<infra::VoskApi> FullGrammarTest::api_;
std::unique_ptr<infra::MultiDecoder> FullGrammarTest::decoder_;

QCoreApplication& ensureApp() {
    static int argc = 1;
    static char name[] = "vc_qt_tests";
    static char* argv[] = {name, nullptr};
    if (QCoreApplication::instance() == nullptr) {
        static QCoreApplication instance(argc, argv);
    }
    return *QCoreApplication::instance();
}

}  // namespace

TEST_F(FullGrammarTest, TheGrammarOfTheOrdersIsBuiltInMillisecondsAndDecodesFasterThanRealTime) {
    for (const std::string voice : {"en", "es"}) {
        const auto grammar = flightGrammar(voice);
        std::size_t phrases = 0;
        for (const auto& entry : grammar) {
            phrases += entry.second.size();
        }
        const auto begin = Clock::now();
        decoder_->setGrammars(grammar);
        const double buildMs = msSince(begin);
        const auto audio = wav(voice == "en" ? "en_heading_270.wav" : "es_rumbo_270.wav");
        ASSERT_TRUE(audio);
        const auto report = infra::feedOffline(*decoder_, *audio, 1000, 2000, 20);
        const double factor = report.decodeSeconds / report.audioSeconds;
        std::cout << "[speech] " << voice << " voice: grammar of " << phrases << " phrases built in " << buildMs
                  << " ms, real time factor " << factor << "\n";
        EXPECT_GT(phrases, 3000u) << "the grammar of the test is not the one of the application";
        EXPECT_LT(buildMs, 1000.0);
        EXPECT_LT(factor, 0.5);
    }
}

TEST_F(FullGrammarTest, EveryPhraseIsRecognizedWithTheFullGrammarInRoomNoise) {
    for (const double noiseRms : {0.0, 150.0}) {
        for (const auto& recording : RECORDINGS) {
            decoder_->setGrammars(flightGrammar(recording.voice));
            const auto audio = wav(recording.file);
            ASSERT_TRUE(audio) << recording.file;
            // as the live microphone: chunks of 20 ms, room noise before and after, the engine closes the utterance itself
            const auto report = infra::feedOffline(*decoder_, noisy(*audio, noiseRms, 1000, 2000), 0, 0, 20);
            const std::string what = std::string(recording.file) + " (" + recording.voice + " voice, noise " +
                                     std::to_string(static_cast<int>(noiseRms)) + ")";
            ASSERT_EQ(report.results.size(), 1u) << what;
            const auto& result = report.results[0];
            EXPECT_EQ(result.text, recording.expected) << what;
            EXPECT_EQ(result.language, recording.language) << what;
            EXPECT_FALSE(result.unknownWords) << what;
            EXPECT_GE(result.confidence, 0.5) << what;
            EXPECT_LT(result.endpointDelayMs, 1500) << what;
        }
    }
}

TEST_F(FullGrammarTest, TheGrammarCanChangeManyTimesWithoutLosingTheRecognizer) {
    // a flight changes the grammar at every checklist item
    auto grammar = flightGrammar("es");
    const auto audio = wav("es_rumbo_270.wav");
    ASSERT_TRUE(audio);
    for (int i = 0; i < 40; ++i) {
        grammar["en"].push_back(i % 2 == 0 ? "checked" : "set");
        decoder_->setGrammars(grammar);
    }
    const auto report = infra::feedOffline(*decoder_, *audio, 1000, 2000, 20);
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].text, "rumbo dos siete cero");
}

namespace {

/** A microphone the test speaks into: raw 16 kHz mono 16 bit PCM */
class PushDevice final : public QIODevice {
public:
    PushDevice() { open(QIODevice::ReadOnly); }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override {
        QMutexLocker lock(&mutex_);
        return static_cast<qint64>(data_.size()) + QIODevice::bytesAvailable();
    }
    void push(const std::int16_t* samples, std::size_t count) {
        {
            QMutexLocker lock(&mutex_);
            data_.append(reinterpret_cast<const char*>(samples), static_cast<qsizetype>(count * sizeof(std::int16_t)));
        }
        emit readyRead();
    }
    /** Forgets what was pushed and not read yet */
    void clear() {
        QMutexLocker lock(&mutex_);
        data_.clear();
    }

protected:
    qint64 readData(char* out, qint64 max) override {
        QMutexLocker lock(&mutex_);
        const qint64 n = std::min<qint64>(max, data_.size());
        std::memcpy(out, data_.constData(), static_cast<std::size_t>(n));
        data_.remove(0, n);
        return n;
    }
    qint64 writeData(const char*, qint64) override { return -1; }

private:
    mutable QMutex mutex_;
    QByteArray data_;
};

/** The recognizer of the session on the real Vosk worker, listening to the PushDevice instead of a microphone */
class TestMicRecognizer final : public app::SpeechRecognizerPort {
public:
    explicit TestMicRecognizer(infra::VoskRecognizer& inner) : inner_(inner) {}
    bool available() const override { return inner_.available(); }
    std::string unavailableReason() const override { return inner_.unavailableReason(); }
    std::vector<std::string> inputDevices() const override { return {"Test microphone"}; }
    void setLanguage(const std::string& language) override { inner_.setLanguage(language); }
    void setGrammar(const std::vector<std::string>& phrases) override { inner_.setGrammar(phrases); }
    void setGrammars(const app::GrammarByLanguage& grammars) override {
        ++grammarChanges;
        lastGrammars = grammars;
        inner_.setGrammars(grammars);
    }
    void setDictation(bool dictation) override { inner_.setDictation(dictation); }
    void start(const std::string&) override {
        QAudioFormat format;
        format.setSampleRate(16000);
        format.setChannelCount(1);
        format.setSampleFormat(QAudioFormat::Int16);
        inner_.startFromSource(&mic, format);
    }
    void stop() override { inner_.stop(); }
    bool running() const override { return inner_.running(); }
    void setSuspended(bool value) override {
        suspended = value;
        inner_.setSuspended(value);
    }
    std::vector<app::SpeechResult> takeResults() override { return inner_.takeResults(); }

    PushDevice mic;
    int grammarChanges = 0;
    bool suspended = false;
    app::GrammarByLanguage lastGrammars;

private:
    infra::VoskRecognizer& inner_;
};

}  // namespace

/** The whole voice path of the application: session -> VoiceControl -> the real recognizer thread -> session */
class VoicePathTest : public ::testing::TestWithParam<std::string> {
protected:
    void SetUp() override {
        ensureApp();
        const infra::VoskLocations locations{{QStringLiteral(VC_VOSK_DEV_DIR)}, {QStringLiteral(VC_VOSK_MODELS_DEV_DIR)}};
        vosk = std::make_unique<infra::VoskRecognizer>(locations);
        if (!vosk->engineLoaded() || vosk->modelPath("en").isEmpty() || vosk->modelPath("es").isEmpty()) {
            GTEST_SKIP() << "The English and Spanish models are not installed: run scripts/fetch_vosk.ps1";
        }
        mic = std::make_unique<TestMicRecognizer>(*vosk);
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.operationMode = app::OperationMode::VoiceRecognition;
        settings.stored.voiceLanguage = GetParam();
        registry.add(std::make_unique<a32x::A32xModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        session->attachVoiceRecognition(mic.get(), &softMute, &log);
        simulator.identity = app::AircraftIdentity{"ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text",
                                                   "FenixA320 CFM SL"};
        simulator.set(a32x::var::AircraftType, 3);
        simulator.set(a32x::var::FcuAltitude, 3000);
        simulator.set(a32x::var::FcuHeading, 90);
        simulator.set(a32x::var::FcuSpeed, 210);
        simulator.set(b38m::var::OnGround, 0);
        tick();
        session->startFlight();
        tick();
        session->pressPrimary();  // unmute
        tickFor(5000);
        // the orders are listened for when the crew expects nothing: the flight in cruise
        for (int i = 0; i < 20 && session->status().phase != domain::FlightPhase::Cruise; ++i) {
            session->nextPhase();
            tickFor(500);
        }
        tickFor(15000);
        voices.played.clear();
        simulator.executed.clear();
        QThread::msleep(2000);  // the worker thread loads the models before it listens to the microphone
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

    /**
     * Says a recording to the recognizer as a microphone would (room noise before and after, in chunks of 20 ms) and waits
     * until the session has logged `expect` `times` times, at most 15 s
     */
    bool say(const char* file, const std::string& expect, int times = 1, double noiseRms = 150.0, double waitMs = 15000.0) {
        const auto audio = wav(file);
        EXPECT_TRUE(audio) << file;
        if (!audio) {
            return false;
        }
        for (int i = 0; i < 600 && mic->suspended; ++i) {
            tick();  // the crew is talking: the captain waits for the end, as in the cockpit
        }
        EXPECT_FALSE(mic->suspended) << "the crew never stops talking";
        const auto samples = noisy(*audio, noiseRms, 2000, 3000).samples;
        for (std::size_t at = 0; at < samples.size(); at += 320) {
            mic->mic.push(samples.data() + at, std::min<std::size_t>(320, samples.size() - at));
        }
        const auto begin = Clock::now();
        while (msSince(begin) < waitMs) {
            QThread::msleep(20);
            tick();
            if (count(expect) >= times) {
                return true;
            }
        }
        return false;
    }
    int count(const std::string& text) const {
        int n = 0;
        for (const auto& entry : session->status().log) {
            n += entry.text.find(text) != std::string::npos ? 1 : 0;
        }
        return n;
    }

    std::unique_ptr<infra::VoskRecognizer> vosk;
    std::unique_ptr<TestMicRecognizer> mic;
    test::FakeSimulator simulator;
    test::FakeButtonInput buttons;
    test::FakeVoices voices;
    test::MemorySettings settings;
    test::FakeClock clock;
    test::FakeHoldObserver softMute;
    test::FakeDiagnosticLog log;
    app::AircraftRegistry registry;
    std::unique_ptr<app::CrewSession> session;
};

TEST_P(VoicePathTest, AnOrderIsHeardAndDoneThroughTheWholePathWithTheRealRecognizer) {
    const bool es = GetParam() == "es";
    ASSERT_EQ(session->status().phase, domain::FlightPhase::Cruise);
    ASSERT_TRUE(say(es ? "es_rumbo_270.wav" : "en_heading_270.wav", "Autopilot order: heading 270"));
    EXPECT_GE(count("Heard: \""), 1);
    EXPECT_TRUE(std::any_of(simulator.executed.begin(), simulator.executed.end(),
                            [](const domain::CockpitAction& a) { return a.name == a32x::var::EncoderHeading; }));
}

TEST_P(VoicePathTest, TheMicrophoneCanBeMutedAndSwitchedOnAgain) {
    const char* file = GetParam() == "es" ? "es_rumbo_270.wav" : "en_heading_270.wav";
    ASSERT_TRUE(say(file, "Autopilot order: heading 270", 1, 0.0));
    session->pressPrimary();  // mute
    tickFor(1000);
    session->pressPrimary();  // on
    tickFor(1000);
    QThread::msleep(1500);
    EXPECT_TRUE(say(file, "Autopilot order: heading 270", 2, 0.0));
}

TEST_P(VoicePathTest, AnOrderIsNotHeardWhenSomethingElseIsExpected) {
    // on the takeoff roll the crew expects the callouts and the rotation: the words of the orders are not in the grammar
    simulator.set(b38m::var::OnGround, 1);  // rolling: the aircraft does not leave the phase by itself
    for (int i = 0; i < 20 && session->status().phase != domain::FlightPhase::Takeoff; ++i) {
        session->previousPhase();
        tickFor(500);
    }
    ASSERT_EQ(session->status().phase, domain::FlightPhase::Takeoff);
    tickFor(10000);
    QThread::msleep(500);
    const bool es = GetParam() == "es";
    EXPECT_FALSE(say(es ? "es_rumbo_270.wav" : "en_heading_270.wav", "Autopilot order: heading 270", 1, 0.0, 5000.0));
    EXPECT_EQ(count("Autopilot order: heading"), 0);
}

INSTANTIATE_TEST_SUITE_P(Languages, VoicePathTest, ::testing::Values("en", "es"));


namespace {

/**
 * Waits (the worker thread runs on its own) until the recognizer reports `expected`, at most `timeoutMs` of real time.
 * The problem follows the seconds of audio the worker has processed, not the clock: on a loaded machine (full suite, CI
 * runner) it first loads the model and then decodes the pushed audio, which can take far longer than the audio lasts.
 * The generous limit only matters when the test fails; a passing run returns as soon as the state is reached.
 */
bool waitForMicrophoneProblem(infra::VoskRecognizer& recognizer, app::MicrophoneProblem expected,
                              int timeoutMs = 30000) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        QCoreApplication::processEvents();
        if (recognizer.microphoneProblem() == expected) {
            return true;
        }
        QThread::msleep(10);
    }
    return recognizer.microphoneProblem() == expected;
}

}  // namespace

TEST(MicrophoneProblem, SilenceIsReportedAfterFiveSecondsAndClearsWithRealAudio) {
    ensureApp();
    PushDevice mic;  // before the recognizer: the worker thread still refers to it until the recognizer is gone
    const infra::VoskLocations locations{{QStringLiteral(VC_VOSK_DEV_DIR)}, {QStringLiteral(VC_VOSK_MODELS_DEV_DIR)}};
    infra::VoskRecognizer vosk(locations);
    if (!vosk.engineLoaded() || vosk.modelPath("en").isEmpty()) {
        GTEST_SKIP() << "The English model is not installed: run scripts/fetch_vosk.ps1";
    }
    vosk.setLanguage("en");
    vosk.setGrammar({"gear up"});
    QAudioFormat format;
    format.setSampleRate(16000);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    vosk.startFromSource(&mic, format);
    EXPECT_EQ(vosk.microphoneProblem(), app::MicrophoneProblem::None);

    const std::vector<std::int16_t> silence(320, 0);  // 20 ms
    for (int chunk = 0; chunk < 200; ++chunk) {       // 4 s: not yet a problem
        mic.push(silence.data(), silence.size());
    }
    QThread::msleep(300);
    QCoreApplication::processEvents();
    EXPECT_EQ(vosk.microphoneProblem(), app::MicrophoneProblem::None);
    for (int chunk = 0; chunk < 100; ++chunk) {  // 6 s in all
        mic.push(silence.data(), silence.size());
    }
    EXPECT_TRUE(waitForMicrophoneProblem(vosk, app::MicrophoneProblem::Silent));

    std::vector<std::int16_t> loud(320);
    for (std::size_t i = 0; i < loud.size(); ++i) {
        loud[i] = static_cast<std::int16_t>(i % 2 == 0 ? 2000 : -2000);
    }
    mic.push(loud.data(), loud.size());
    EXPECT_TRUE(waitForMicrophoneProblem(vosk, app::MicrophoneProblem::None));

    vosk.stop();
    EXPECT_EQ(vosk.microphoneProblem(), app::MicrophoneProblem::None);
}

namespace {

/** 16 kHz mono 16 bit PCM of the format the tests push into the recognizer */
QAudioFormat testFormat() {
    QAudioFormat format;
    format.setSampleRate(16000);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    return format;
}

/** Pushes `samples` into `mic` in chunks of 20 ms, as a microphone delivers them */
void pushInChunks(PushDevice& mic, const std::vector<std::int16_t>& samples) {
    for (std::size_t at = 0; at < samples.size(); at += 320) {
        mic.push(samples.data() + at, std::min<std::size_t>(320, samples.size() - at));
    }
}

}  // namespace

// The microphone switched off with audio still waiting to be decoded: once stop() has returned, the recognizer thread
// must not touch the audio source again, so its owner may destroy it at once (the crash of the primary button tests:
// the thread read, or disconnected from, a device that the test had already destroyed).
TEST(RecognizerSource, CanBeDestroyedRightAfterStopWhileAudioIsStillQueued) {
    ensureApp();
    const infra::VoskLocations locations{{QStringLiteral(VC_VOSK_DEV_DIR)}, {QStringLiteral(VC_VOSK_MODELS_DEV_DIR)}};
    infra::VoskRecognizer vosk(locations);
    const auto audio = wav("en_heading_270.wav");
    if (!vosk.engineLoaded() || vosk.modelPath("en").isEmpty() || !audio) {
        GTEST_SKIP() << "The English model is not installed: run scripts/fetch_vosk.ps1";
    }
    vosk.setLanguage("en");
    vosk.setGrammars(flightGrammar("en"));
    const auto samples = noisy(*audio, 150.0, 1000, 1000).samples;
    for (int round = 0; round < 20; ++round) {
        auto mic = std::make_unique<PushDevice>();
        vosk.startFromSource(mic.get(), testFormat());
        pushInChunks(*mic, samples);  // far more than the thread decodes before the stop below
        vosk.stop();
        mic.reset();
    }
    QThread::msleep(500);  // the thread works through what was queued for the destroyed devices
    QCoreApplication::processEvents();
}

// The primary button pressed again and again (microphone off, on) while the captain speaks: the recognizer survives it
// and still hears the next order.
TEST(RecognizerSource, TheMicrophoneSurvivesBeingSwitchedOffAndOnWhileAudioArrives) {
    ensureApp();
    PushDevice mic;  // before the recognizer: it outlives it
    const infra::VoskLocations locations{{QStringLiteral(VC_VOSK_DEV_DIR)}, {QStringLiteral(VC_VOSK_MODELS_DEV_DIR)}};
    infra::VoskRecognizer vosk(locations);
    const auto audio = wav("en_heading_270.wav");
    if (!vosk.engineLoaded() || vosk.modelPath("en").isEmpty() || !audio) {
        GTEST_SKIP() << "The English model is not installed: run scripts/fetch_vosk.ps1";
    }
    vosk.setLanguage("en");
    vosk.setGrammars(flightGrammar("en"));
    const auto samples = noisy(*audio, 150.0, 200, 200).samples;
    const std::vector<std::int16_t> part(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(samples.size() / 3));
    for (int round = 0; round < 50; ++round) {
        vosk.startFromSource(&mic, testFormat());
        pushInChunks(mic, part);
        if (round % 5 == 0) {
            vosk.setSuspended(true);  // the crew speaks or the soft mute is held for a moment
            pushInChunks(mic, part);
            vosk.setSuspended(false);
        }
        vosk.stop();
    }
    mic.clear();  // what was said while it was off
    (void)vosk.takeResults();

    vosk.startFromSource(&mic, testFormat());
    pushInChunks(mic, noisy(*audio, 150.0, 2000, 3000).samples);
    // the thread may still be working through the rounds above: the microphone keeps delivering room noise meanwhile
    std::vector<std::int16_t> room(320);
    std::mt19937 rng(11);
    std::normal_distribution<double> noise(0.0, 150.0);
    std::vector<app::SpeechResult> heard;
    for (int waited = 0; waited < 60000 && heard.empty(); waited += 20) {
        for (auto& sample : room) {
            sample = static_cast<std::int16_t>(noise(rng));
        }
        mic.push(room.data(), room.size());
        QThread::msleep(20);
        QCoreApplication::processEvents();
        heard = vosk.takeResults();
    }
    ASSERT_EQ(heard.size(), 1u);
    EXPECT_EQ(heard[0].text, "heading two seven zero");
    vosk.stop();
}
