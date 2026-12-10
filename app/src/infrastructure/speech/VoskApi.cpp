#include "infrastructure/speech/VoskApi.h"

#include <QDir>
#include <QFileInfo>
#include <QLibrary>

namespace vc::infra {

VoskApi::~VoskApi() = default;

std::shared_ptr<VoskApi> VoskApi::load(const QStringList& directories, QString* error) {
    QString lastError;
    for (const QString& directory : directories) {
        const QString path = QDir(directory).filePath(QStringLiteral("libvosk.dll"));
        if (!QFileInfo::exists(path)) {
            continue;
        }
        // libvosk.dll needs the MinGW runtime shipped beside it. Windows does not look in the folder of the DLL
        // for its dependencies, but in the folder of the exe and then in PATH, where another, incompatible
        // libstdc++ may be found (e.g. the one of Git for Windows): "The specified procedure could not be
        // found". Loading the shipped runtime first by its full path makes the loader reuse it.
        for (const char* runtime : {"libwinpthread-1.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll"}) {
            const QString runtimePath = QDir(directory).filePath(QString::fromLatin1(runtime));
            if (QFileInfo::exists(runtimePath)) {
                QLibrary(runtimePath).load();  // stays loaded for the life of the process
            }
        }
        auto library = std::make_unique<QLibrary>(path);
        if (!library->load()) {
            lastError = path + ": " + library->errorString();
            continue;
        }
        auto api = std::make_shared<VoskApi>();
        const auto resolve = [&library](auto& target, const char* name) {
            target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(library->resolve(name));
            return target != nullptr;
        };
        const bool ok = resolve(api->modelNew, "vosk_model_new") && resolve(api->modelFree, "vosk_model_free") &&
                        resolve(api->recognizerNew, "vosk_recognizer_new") &&
                        resolve(api->recognizerNewGrm, "vosk_recognizer_new_grm") &&
                        resolve(api->recognizerSetGrm, "vosk_recognizer_set_grm") &&
                        resolve(api->recognizerSetWords, "vosk_recognizer_set_words") &&
                        resolve(api->recognizerAcceptWaveform, "vosk_recognizer_accept_waveform_s") &&
                        resolve(api->recognizerResult, "vosk_recognizer_result") &&
                        resolve(api->recognizerFinalResult, "vosk_recognizer_final_result") &&
                        resolve(api->recognizerReset, "vosk_recognizer_reset") &&
                        resolve(api->recognizerFree, "vosk_recognizer_free") &&
                        resolve(api->setLogLevel, "vosk_set_log_level");
        if (!ok) {
            lastError = path + ": not a Vosk library of a supported version";
            continue;
        }
        api->setLogLevel(-1);  // the engine logs to stderr: the application has its own log
        api->library_ = std::move(library);
        return api;
    }
    if (error != nullptr) {
        *error = lastError.isEmpty() ? QStringLiteral("libvosk.dll not found (run scripts/fetch_vosk.ps1)") : lastError;
    }
    return nullptr;
}

}  // namespace vc::infra
