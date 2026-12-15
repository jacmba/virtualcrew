#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include <QAudioDevice>
#include <QAudioFormat>
#include <QMap>
#include <QObject>
#include <QString>

#include "application/ports/SpeechRecognizerPort.h"
#include "infrastructure/speech/MultiDecoder.h"
#include "infrastructure/speech/PcmConverter.h"
#include "infrastructure/speech/VoskApi.h"

class QAudioSource;
class QTimer;
class QIODevice;

namespace vc::infra {

/** What the recognizer thread and the thread of the session share */
struct RecognizerShared {
    std::mutex mutex;
    /** Results waiting to be taken by the session */
    std::vector<app::SpeechResult> results;
    /** The phrases to listen for, by language of the model */
    app::GrammarByLanguage grammars;
    /** The audio is dropped (soft mute) */
    std::atomic<bool> suspended{false};
    /** Free dictation instead of the grammar */
    std::atomic<bool> dictation{false};
    /** app::MicrophoneProblem of the audio the worker receives */
    std::atomic<int> microphoneProblem{0};
    /** Last problem of the worker (model, microphone), empty if none */
    std::string error;
    /**
     * The audio source of the caller (startFromSource: tests), null when not listening to one. The session clears it in
     * stop() and the worker touches the source only while it holds `sourceMutex` and finds it here: once stop() has
     * returned, the owner may destroy the source although the worker still has its readyRead calls queued.
     */
    std::mutex sourceMutex;
    QIODevice* source = nullptr;
};

/**
 * Runs on the recognizer thread: opens the microphone (QAudioSource), brings the audio to 16 kHz mono and feeds the
 * Vosk decoder; the results are queued in the shared state. The session never waits for it.
 */
class RecognizerWorker final : public QObject {
    Q_OBJECT
public:
    RecognizerWorker(std::shared_ptr<VoskApi> api, std::shared_ptr<RecognizerShared> shared);
    ~RecognizerWorker() override;

    /** The check of the microphone runs this often (milliseconds) */
    static constexpr int WATCHDOG_MS = 10000;
    /** Seconds of audio with speech energy (and no result) until the log warns */
    static constexpr double LOUD_WITHOUT_RESULT_S = 12.0;
    /** The level (RMS of the 16 bit samples of a chunk) from which a chunk counts as speech energy */
    static constexpr double SPEECH_RMS = 400.0;
    /** A microphone whose peak stays under this (16 bit samples) is silent or off */
    static constexpr int MIN_PEAK = 30;
    /** Seconds of audio under MIN_PEAK until the microphone is reported silent */
    static constexpr double SILENT_AFTER_S = 5.0;
    /** Seconds without listening (soft mute, the crew speaking) until the log warns */
    static constexpr double LONG_SUSPENSION_S = 60.0;

public slots:
    /**
     * Loads the models (language -> folder) if they are not (or others are) loaded and opens the device. The dictation
     * is done by the model of `voiceLanguage`.
     */
    void start(const QAudioDevice& device, const QMap<QString, QString>& models, const QString& voiceLanguage);
    /** The same with audio from `source` (raw PCM of `format`, not owned) instead of a microphone: tests */
    void startFromSource(QIODevice* source, const QAudioFormat& format, const QMap<QString, QString>& models,
                         const QString& voiceLanguage);
    void stop();
    /** Applies the grammar and the dictation mode of the shared state */
    void modeChanged();
    void suspendedChanged();

private:
    bool loadModels(const QMap<QString, QString>& models, const QString& voiceLanguage);
    void onReadyRead();
    void feed(const std::int16_t* samples, std::size_t count);
    /** What the microphone delivered, for the log: a silent recognizer must be explained by it */
    struct AudioStats {
        double seconds = 0.0;
        double suspendedSeconds = 0.0;
        double suspendedRunSeconds = 0.0;
        double loudSinceResult = 0.0;
        double nextWarnAt = LOUD_WITHOUT_RESULT_S;
        int peak = 0;
        int results = 0;
        long long chunks = 0;
        long long chunksAtLastWatch = 0;
        bool silentWarned = false;
        bool quietWarned = false;
        bool suspensionWarned = false;
    };
    void beginStats();
    [[nodiscard]] QString statsSummary() const;
    void watchAudio();
    void fail(const QString& message);
    void setMicrophoneProblem(app::MicrophoneProblem problem);

    std::shared_ptr<VoskApi> api_;
    std::shared_ptr<RecognizerShared> shared_;
    std::unique_ptr<MultiDecoder> decoder_;
    QMap<QString, QString> models_;
    QString voiceLanguage_;
    std::unique_ptr<QAudioSource> source_;
    QIODevice* io_ = nullptr;
    /** readyRead of io_: disconnected by its handle, the device of the caller may be gone already */
    QMetaObject::Connection readyRead_;
    QAudioFormat format_;
    std::unique_ptr<Resampler> resampler_;
    bool wasSuspended_ = false;
    AudioStats stats_;
    QTimer* watchdog_ = nullptr;
};

}  // namespace vc::infra
