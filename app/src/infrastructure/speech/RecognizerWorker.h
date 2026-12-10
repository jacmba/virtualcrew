#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include <QAudioDevice>
#include <QAudioFormat>
#include <QObject>
#include <QString>

#include "application/ports/SpeechRecognizerPort.h"
#include "infrastructure/speech/PcmConverter.h"
#include "infrastructure/speech/VoskApi.h"
#include "infrastructure/speech/VoskDecoder.h"

class QAudioSource;
class QIODevice;

namespace vc::infra {

/** What the recognizer thread and the thread of the session share */
struct RecognizerShared {
    std::mutex mutex;
    /** Results waiting to be taken by the session */
    std::vector<app::SpeechResult> results;
    std::vector<std::string> grammar;
    /** The audio is dropped (soft mute) */
    std::atomic<bool> suspended{false};
    /** Free dictation instead of the grammar */
    std::atomic<bool> dictation{false};
    /** Last problem of the worker (model, microphone), empty if none */
    std::string error;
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

public slots:
    /** Loads the model if it is not (or another one is) loaded and opens the device */
    void start(const QAudioDevice& device, const QString& modelPath);
    void stop();
    /** Applies the grammar and the dictation mode of the shared state */
    void modeChanged();
    void suspendedChanged();

private:
    void onReadyRead();
    void feed(const std::int16_t* samples, std::size_t count);
    void fail(const QString& message);

    std::shared_ptr<VoskApi> api_;
    std::shared_ptr<RecognizerShared> shared_;
    std::unique_ptr<VoskDecoder> decoder_;
    QString modelPath_;
    std::unique_ptr<QAudioSource> source_;
    QIODevice* io_ = nullptr;
    QAudioFormat format_;
    std::unique_ptr<Resampler> resampler_;
    bool wasSuspended_ = false;
};

}  // namespace vc::infra
