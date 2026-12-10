#pragma once

#include <memory>

#include <QString>
#include <QStringList>

class QLibrary;

namespace vc::infra {

/**
 * The functions of the Vosk engine (libvosk.dll, Apache-2.0, https://github.com/alphacep/vosk-api) that the adapter
 * uses, resolved at run time: Virtual Crew builds and starts without the engine, the Voice recognition mode then
 * reports that it is not available. The prototypes are those of vosk_api.h.
 */
struct VoskApi {
    using Model = void;
    using Recognizer = void;

    Model* (*modelNew)(const char* path) = nullptr;
    void (*modelFree)(Model*) = nullptr;
    Recognizer* (*recognizerNew)(Model*, float sampleRate) = nullptr;
    Recognizer* (*recognizerNewGrm)(Model*, float sampleRate, const char* grammar) = nullptr;
    void (*recognizerSetGrm)(Recognizer*, const char* grammar) = nullptr;
    void (*recognizerSetWords)(Recognizer*, int words) = nullptr;
    /** 1: the utterance is complete (a result is ready), 0: more audio needed, -1: error. `length` in samples */
    int (*recognizerAcceptWaveform)(Recognizer*, const short* data, int length) = nullptr;
    const char* (*recognizerResult)(Recognizer*) = nullptr;
    const char* (*recognizerFinalResult)(Recognizer*) = nullptr;
    void (*recognizerReset)(Recognizer*) = nullptr;
    void (*recognizerFree)(Recognizer*) = nullptr;
    void (*setLogLevel)(int) = nullptr;

    ~VoskApi();

    /** Loads libvosk.dll from the first of the directories that has it (its MinGW runtime DLLs sit next to it) */
    static std::shared_ptr<VoskApi> load(const QStringList& directories, QString* error);

private:
    std::unique_ptr<QLibrary> library_;
};

}  // namespace vc::infra
