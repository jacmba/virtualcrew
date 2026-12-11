#include "ListenMode.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <set>
#include <sstream>
#include <utility>

#include <QCoreApplication>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QTimer>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/b38m/B38mModule.h"
#include "application/VoiceControl.h"
#include "application/crew/AutoflightReadback.h"
#include "application/voice/SpeechText.h"
#include "application/voice/SpokenAutoflightOrder.h"
#include "application/voice/VoiceTestGrammar.h"
#include "infrastructure/audio/QtVoicePlayer.h"
#include "infrastructure/speech/MultiDecoder.h"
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

/** The phrases of the test grammar: the text of the catalogue phrases (with their language) and a few more */
std::vector<app::RecognizedPhrase> testPhrases(const ListenOptions& options) {
    std::vector<app::RecognizedPhrase> phrases;
    if (!options.expect.isEmpty()) {
        for (const QString& item : options.expect.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const auto colon = item.indexOf(QLatin1Char(':'));
            const bool tagged = colon == 2;
            phrases.emplace_back(item.mid(tagged ? colon + 1 : 0).trimmed().toStdString(),
                                 tagged ? item.left(colon).toStdString() : std::string());
        }
        return phrases;
    }
    const infra::QtVoicePlayer voices(options.voicesDir, options.language.toStdString());
    for (const auto& id : app::testGrammarPhraseIds()) {
        if (const auto text = voices.text(id)) {
            phrases.emplace_back(*text, voices.recognitionLanguage(id));
        }
    }
    if (options.language == QLatin1String("en")) {
        for (const auto& text : app::testGrammarExtraPhrases()) {
            phrases.emplace_back(text, "en");
        }
    }
    return phrases;
}

void printGrammar(const app::GrammarByLanguage& grammars) {
    for (const auto& [language, phrases] : grammars) {
        print(QStringLiteral("Grammar of the %1 model (%2 phrases, anything else is rejected):")
                  .arg(QString::fromStdString(language))
                  .arg(phrases.size()));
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
}

/** A recognizer that only keeps the grammar the application asks for and gives back the results it is handed */
class ReplayRecognizer final : public app::SpeechRecognizerPort {
public:
    [[nodiscard]] bool available() const override { return true; }
    [[nodiscard]] std::string unavailableReason() const override { return {}; }
    [[nodiscard]] std::vector<std::string> inputDevices() const override { return {}; }
    void setLanguage(const std::string&) override {}
    void setGrammar(const std::vector<std::string>&) override {}
    void setGrammars(const app::GrammarByLanguage& value) override { grammars = value; }
    void start(const std::string&) override { running_ = true; }
    void stop() override { running_ = false; }
    [[nodiscard]] bool running() const override { return running_; }
    void setSuspended(bool) override {}
    [[nodiscard]] std::vector<app::SpeechResult> takeResults() override { return std::exchange(results, {}); }

    app::GrammarByLanguage grammars;
    std::vector<app::SpeechResult> results;

private:
    bool running_ = false;
};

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
    recognizer.setLanguage(options.language.toStdString());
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

    // the models of the language of the voice, and the grammar exactly as the application asks for it
    const auto loadStart = std::chrono::steady_clock::now();
    infra::MultiDecoder decoder(api);
    for (const auto& language : recognizer.neededLanguages()) {
        const QString model = recognizer.modelPath(language);
        if (!decoder.addModel(language, model, &error)) {
            print(error);
            return 2;
        }
        print(QStringLiteral("Model %1 (%2)").arg(QString::fromStdString(language), model));
    }
    print(QStringLiteral("Models loaded in %1 ms")
              .arg(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - loadStart).count()));

    ReplayRecognizer replay;
    app::VoiceControl control;
    class ConsoleLog final : public app::DiagnosticLog {
    public:
        void info(const std::string&) override {}
        void warning(const std::string& message) override { print(QString::fromStdString(message)); }
    } log;
    control.attach(&replay, nullptr, &log);
    app::Settings settings;
    settings.operationMode = app::OperationMode::VoiceRecognition;
    settings.voiceLanguage = options.language.toStdString();
    control.configure(settings);
    control.setPrimaryPhrases(testPhrases(options), {});
    control.toggleHardMute();
    const std::string voiceLanguage = options.language.toStdString();
    if (options.dictation) {
        decoder.setDictation(true, voiceLanguage);
        print(QStringLiteral("Free dictation (no grammar) with the %1 model").arg(options.language));
    } else {
        decoder.setGrammars(replay.grammars);
        printGrammar(replay.grammars);
    }

    // what each model hears on its own, then what the application makes of the audio heard by all of them
    const auto describe = [](const app::SpeechResult& result) {
        return QStringLiteral("\"%1\"  confidence %2").arg(QString::fromStdString(result.text)).arg(result.confidence, 0, 'f', 2);
    };
    print(QStringLiteral("%1: %2 s of audio at %3 Hz, %4 ms of silence before it")
              .arg(options.file)
              .arg(audio->seconds(), 0, 'f', 2)
              .arg(audio->sampleRate)
              .arg(options.leadMs));
    if (!options.dictation && replay.grammars.size() > 1) {
        for (const auto& [language, phrases] : replay.grammars) {
            infra::VoskDecoder single(api);
            single.loadModel(recognizer.modelPath(language), &error);
            single.setGrammar(phrases);
            const auto alone = infra::feedOffline(single, *audio, options.leadMs);
            QString heard;
            for (const auto& result : alone.results) {
                heard += (heard.isEmpty() ? QString() : QStringLiteral(" | ")) + describe(result);
            }
            print(QStringLiteral("  %1 model alone: %2")
                      .arg(QString::fromStdString(language), heard.isEmpty() ? QStringLiteral("nothing") : heard));
        }
    }
    const auto report = infra::feedOffline(decoder, *audio, options.leadMs);
    print(QStringLiteral("  decoded in %1 ms with %2 active model(s)")
              .arg(report.decodeSeconds * 1000.0, 0, 'f', 0)
              .arg(decoder.activeLanguages().size()));
    if (report.results.empty()) {
        print(QStringLiteral("  nothing recognized (silence or noise)"));
    }
    replay.results = report.results;
    for (const auto& heard : control.poll()) {
        print(QStringLiteral("  %1").arg(QString::fromStdString(heard.describe())));
    }
    std::string transcript;
    for (const auto& result : report.results) {
        transcript += (transcript.empty() ? "" : " ") + result.text;
    }
    if (options.dictation) {
        // what a spoken briefing would make of it
        for (const auto kind : {domain::BriefingKind::Takeoff, domain::BriefingKind::Approach}) {
            QString line;
            const auto values = options.aircraft == QStringLiteral("a32x")
                                    ? a32x::A32xModule().parseSpokenBriefing(kind, transcript, voiceLanguage)
                                    : b38m::B38mModule().parseSpokenBriefing(kind, transcript, voiceLanguage);
            for (const auto& [key, value] : values) {
                line += QStringLiteral(" %1=%2").arg(QString::fromStdString(key), QString::fromStdString(value));
            }
            print(QStringLiteral("%1 briefing understood:%2")
                      .arg(kind == domain::BriefingKind::Takeoff ? QStringLiteral("Takeoff") : QStringLiteral("Approach"),
                           line.isEmpty() ? QStringLiteral(" nothing") : line));
        }
    }
    return 0;
}

int runOrder(const ListenOptions& options) {
    const std::string text = options.order.toStdString();
    const std::string language = options.language.toStdString();
    if (text.empty()) {
        // every word of the grammar, to check them against the vocabulary of the models (scripts/vosk_oov.py)
        std::set<std::string> words;
        for (const auto& list : {app::autoflightOrderPhrases(language), app::autoflightOrderPhrases("en", true),
                                 app::autoflightModePhrases()}) {
            for (const auto& phrase : list) {
                std::istringstream stream(phrase);
                for (std::string word; stream >> word;) {
                    words.insert(word);
                }
            }
        }
        for (const auto& word : words) {
            print(QString::fromStdString(word));
        }
        return 0;
    }
    const auto spoken = app::parseSpokenAutoflightOrder(text, language);
    print(QStringLiteral("\"%1\" (%2 voice)").arg(options.order, options.language));
    switch (spoken.result) {
        case app::SpokenAutoflight::Result::NotAnOrder: print(QStringLiteral("  not an autopilot order")); break;
        case app::SpokenAutoflight::Result::Invalid:
            print(QStringLiteral("  an order that cannot be done: %1").arg(QString::fromStdString(spoken.reason)));
            break;
        case app::SpokenAutoflight::Result::Order: {
            QString ids;
            for (const auto& id : app::crew::autoflightReadback(spoken.order)) {
                ids += (ids.isEmpty() ? QString() : QStringLiteral(" ")) + QString::fromStdString(std::string(id));
            }
            print(QStringLiteral("  order: %1").arg(QString::fromStdString(app::crew::describeAutoflight(spoken.order))));
            print(QStringLiteral("  readback phrases: %1").arg(ids));
            break;
        }
    }
    const auto phrases = app::autoflightOrderPhrases(language);
    const auto modes = app::autoflightModePhrases();
    const bool inGrammar = std::find(phrases.begin(), phrases.end(), text) != phrases.end() ||
                           std::find(modes.begin(), modes.end(), text) != modes.end();
    print(QStringLiteral("  grammar: %1 order phrases and %2 mode phrases, this one %3")
              .arg(phrases.size())
              .arg(modes.size())
              .arg(inGrammar ? QStringLiteral("is in it") : QStringLiteral("is not in it (the recognizer would not offer it)")));
    return 0;
}

int runListen(const ListenOptions& options) {
    infra::VoskRecognizer recognizer(infra::defaultVoskLocations());
    recognizer.setLanguage(options.language.toStdString());
    if (!recognizer.available()) {
        print(QStringLiteral("Speech recognition not available: %1").arg(QString::fromStdString(recognizer.unavailableReason())));
        return 2;
    }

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
    control.setPrimaryPhrases(testPhrases(options), {});
    control.toggleHardMute();  // the primary button of the application: listening

    print(QStringLiteral("Listening on %1. Say a phrase of the grammar, wait for the result. Ctrl+C quits.")
              .arg(options.device.isEmpty() ? QStringLiteral("the default input device") : options.device));
    print(QStringLiteral("(the first start loads the models: about a second)"));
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
