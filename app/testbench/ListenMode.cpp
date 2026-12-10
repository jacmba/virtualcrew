#include "ListenMode.h"

#include <chrono>
#include <cstdio>

#include <QCoreApplication>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QTimer>

#include "aircraft/b38m/briefing/B38mSpokenBriefing.h"
#include "application/VoiceControl.h"
#include "application/voice/SpeechText.h"
#include "application/voice/VoiceTestGrammar.h"
#include "infrastructure/audio/QtVoicePlayer.h"
#include "infrastructure/speech/OfflineFeed.h"
#include "infrastructure/speech/VoskRecognizer.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace vc::testbench {

namespace {

void print(const QString& text) {
    std::fputs(text.toLocal8Bit().constData(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

/** The phrases of the test grammar: the text of the catalogue phrases and a few more */
std::vector<std::string> testPhrases(const QString& voicesDir, const QString& language) {
    const infra::QtVoicePlayer voices(voicesDir, language.toStdString());
    std::vector<std::string> phrases;
    for (const auto& id : app::testGrammarPhraseIds()) {
        if (const auto text = voices.text(id)) {
            phrases.push_back(app::normalizeSpeech(*text));
        }
    }
    for (const auto& text : app::testGrammarExtraPhrases()) {
        phrases.push_back(app::normalizeSpeech(text));
    }
    return phrases;
}

void printGrammar(const std::vector<std::string>& phrases) {
    print(QStringLiteral("Grammar (%1 phrases + say again, stand by; anything else is rejected):").arg(phrases.size()));
    QString line;
    for (const auto& phrase : phrases) {
        const QString item = QString::fromStdString(phrase) + QStringLiteral(" | ");
        if (line.size() + item.size() > 100) {
            print(QStringLiteral("  ") + line);
            line.clear();
        }
        line += item;
    }
    if (!line.isEmpty()) {
        print(QStringLiteral("  ") + line);
    }
}

}  // namespace

void attachConsole() {
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != nullptr && out != INVALID_HANDLE_VALUE) {
        return;  // started with the output redirected (a pipe or a file): keep it
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) {
        FILE* stream = nullptr;
        freopen_s(&stream, "CONOUT$", "w", stdout);
        freopen_s(&stream, "CONOUT$", "w", stderr);
    }
}

int runListDevices() {
    const auto devices = QMediaDevices::audioInputs();
    const auto defaultDevice = QMediaDevices::defaultAudioInput();
    print(QStringLiteral("%1 audio input device(s):").arg(devices.size()));
    for (const auto& device : devices) {
        print(QStringLiteral("  %1%2").arg(device.description(), device == defaultDevice ? QStringLiteral("  (default)") : QString()));
    }
    return 0;
}

int runListenFile(const ListenOptions& options) {
    infra::VoskRecognizer recognizer(infra::defaultVoskLocations());
    if (!recognizer.available()) {
        print(QStringLiteral("Speech recognition not available: %1").arg(QString::fromStdString(recognizer.unavailableReason())));
        return 2;
    }
    QString error;
    const auto audio = infra::readWav(options.file, &error);
    if (!audio) {
        print(error);
        return 2;
    }
    auto api = infra::VoskApi::load(infra::defaultVoskLocations().libraryDirs, &error);
    infra::VoskDecoder decoder(api);
    const QString model = recognizer.modelPath(options.language.toStdString());
    const auto loadStart = std::chrono::steady_clock::now();
    if (!decoder.loadModel(model, &error)) {
        print(error);
        return 2;
    }
    const auto phrases = testPhrases(options.voicesDir, options.language);
    if (options.dictation) {
        decoder.setDictation(true);
        print(QStringLiteral("Free dictation (no grammar)"));
    } else {
        decoder.setGrammar(phrases);
        printGrammar(phrases);
    }
    print(QStringLiteral("Model %1 loaded in %2 ms").arg(model).arg(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - loadStart).count()));

    const auto report = infra::feedOffline(decoder, *audio);
    print(QStringLiteral("%1: %2 s of audio at %3 Hz, decoded in %4 ms").arg(options.file).arg(audio->seconds(), 0, 'f', 2).arg(audio->sampleRate).arg(report.decodeSeconds * 1000.0, 0, 'f', 0));
    if (report.results.empty()) {
        print(QStringLiteral("  nothing recognized (silence or noise)"));
    }
    for (const auto& result : report.results) {
        const bool accepted = !result.unknownWords && result.confidence >= app::VoiceControl::MIN_CONFIDENCE;
        print(QStringLiteral("  \"%1\"  confidence %2  %3  end of speech to result %4 ms")
                  .arg(QString::fromStdString(result.text))
                  .arg(result.confidence, 0, 'f', 2)
                  .arg(accepted ? QStringLiteral("ACCEPTED") : QStringLiteral("rejected"))
                  .arg(result.endpointDelayMs));
    }
    if (options.dictation) {
        // what a spoken briefing would make of it
        std::string transcript;
        for (const auto& result : report.results) {
            transcript += (transcript.empty() ? "" : " ") + result.text;
        }
        for (const auto kind : {domain::BriefingKind::Takeoff, domain::BriefingKind::Approach}) {
            QString line;
            for (const auto& [key, value] : b38m::parseSpokenBriefing(kind, transcript)) {
                line += QStringLiteral(" %1=%2").arg(QString::fromStdString(key), QString::fromStdString(value));
            }
            print(QStringLiteral("%1 briefing understood:%2")
                      .arg(kind == domain::BriefingKind::Takeoff ? QStringLiteral("Takeoff") : QStringLiteral("Approach"),
                           line.isEmpty() ? QStringLiteral(" nothing") : line));
        }
    }
    return 0;
}

int runListen(const ListenOptions& options) {
    infra::VoskRecognizer recognizer(infra::defaultVoskLocations());
    recognizer.setLanguage(options.language.toStdString());
    if (!recognizer.available()) {
        print(QStringLiteral("Speech recognition not available: %1").arg(QString::fromStdString(recognizer.unavailableReason())));
        return 2;
    }
    const auto phrases = testPhrases(options.voicesDir, options.language);
    printGrammar(phrases);

    // the same judgement as the application: unmuted, every phrase of the grammar counts as what the captain can say
    class ConsoleLog final : public app::DiagnosticLog {
    public:
        void info(const std::string&) override {}
        void warning(const std::string& message) override { print(QString::fromStdString(message)); }
    } log;
    app::VoiceControl control;
    control.attach(&recognizer, nullptr, &log);
    app::Settings settings;
    settings.operationMode = app::OperationMode::VoiceRecognition;
    settings.audioInputDevice = options.device.toStdString();
    settings.voiceLanguage = options.language.toStdString();
    control.configure(settings);
    control.setPrimaryPhrases(phrases);
    control.toggleHardMute();  // the primary button of the application: listening

    print(QStringLiteral("Listening on %1. Say a phrase of the grammar, wait for the result. Ctrl+C quits.")
              .arg(options.device.isEmpty() ? QStringLiteral("the default input device") : options.device));
    print(QStringLiteral("(the first start loads the model: about a second)"));
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&control] {
        for (const auto& heard : control.poll()) {
            print(QString::fromStdString(heard.describe()));
        }
    });
    poll.start(50);
    return QCoreApplication::exec();
}

}  // namespace vc::testbench
