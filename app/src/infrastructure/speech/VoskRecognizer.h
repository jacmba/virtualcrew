#pragma once

#include <memory>

#include <QAudioFormat>
#include <QObject>
#include <QStringList>
#include <QThread>

#include "application/ports/SpeechRecognizerPort.h"
#include "infrastructure/speech/RecognizerWorker.h"
#include "infrastructure/speech/VoskApi.h"

namespace vc::infra {

/** Where the engine and the models are looked for */
struct VoskLocations {
    /** Folders that may hold libvosk.dll (next to the executable, the development copy in third_party/vosk/bin) */
    QStringList libraryDirs;
    /** Folders with one model folder per language: <root>/<lang>/am, conf, graph (models/ next to the executable, models/vosk) */
    QStringList modelRoots;
};

/**
 * Next to the executable (libvosk.dll, models/<lang>) as the installer lays them out, then the development folders of
 * the build (third_party/vosk, models/vosk) where scripts/fetch_vosk.ps1 puts them
 */
[[nodiscard]] VoskLocations defaultVoskLocations();

/**
 * The speech recognizer on Vosk (offline) with the microphone captured by Qt Multimedia. The engine is loaded at run
 * time and the model when the microphone is opened; the audio capture and the decoding run on a thread of their own.
 * Needs a QGuiApplication (audio devices) only to list the devices and to start listening.
 */
class VoskRecognizer final : public QObject, public app::SpeechRecognizerPort {
    Q_OBJECT
public:
    explicit VoskRecognizer(VoskLocations locations, QObject* parent = nullptr);
    ~VoskRecognizer() override;

    [[nodiscard]] bool available() const override;
    [[nodiscard]] std::string unavailableReason() const override;
    [[nodiscard]] std::vector<std::string> inputDevices() const override;
    void setLanguage(const std::string& language) override { language_ = language; }
    void setGrammar(const std::vector<std::string>& phrases) override;
    void setGrammars(const app::GrammarByLanguage& grammars) override;
    void setDictation(bool dictation) override;
    void start(const std::string& inputDevice) override;
    /**
     * Listens to `source` (raw PCM of `format`, readyRead when it has more) instead of a microphone: tests. The caller
     * owns it and may destroy it as soon as stop() has returned (the recognizer thread no longer touches it then).
     */
    void startFromSource(QIODevice* source, const QAudioFormat& format);
    void stop() override;
    [[nodiscard]] bool running() const override { return running_; }
    void setSuspended(bool suspended) override;
    [[nodiscard]] std::vector<app::SpeechResult> takeResults() override;
    [[nodiscard]] app::MicrophoneProblem microphoneProblem() const override;

    /** The model folder for a language, empty if it is not installed */
    [[nodiscard]] QString modelPath(const std::string& language) const;
    /** The languages of the models the voice language needs (the voice language first), see recognitionLanguages() */
    [[nodiscard]] std::vector<std::string> neededLanguages() const;
    /** The engine DLL was loaded */
    [[nodiscard]] bool engineLoaded() const { return api_ != nullptr; }

private:
    void ensureWorker();

    VoskLocations locations_;
    std::shared_ptr<VoskApi> api_;
    QString engineError_;
    std::string language_ = "en";
    std::shared_ptr<RecognizerShared> shared_ = std::make_shared<RecognizerShared>();
    QThread thread_;
    RecognizerWorker* worker_ = nullptr;
    bool running_ = false;
};

}  // namespace vc::infra
