#include "infrastructure/speech/VoskRecognizer.h"

#include <algorithm>
#include <utility>

#include <QAudioDevice>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QMediaDevices>

#include "application/voice/SpeechWords.h"

namespace vc::infra {

VoskLocations defaultVoskLocations() {
    VoskLocations locations;
    const QString exe = QCoreApplication::applicationDirPath();
    locations.libraryDirs << exe;
    locations.modelRoots << exe + QStringLiteral("/models");
#ifdef VC_VOSK_DEV_DIR
    locations.libraryDirs << QStringLiteral(VC_VOSK_DEV_DIR);
#endif
#ifdef VC_VOSK_MODELS_DEV_DIR
    locations.modelRoots << QStringLiteral(VC_VOSK_MODELS_DEV_DIR);
#endif
    return locations;
}

VoskRecognizer::VoskRecognizer(VoskLocations locations, QObject* parent)
    : QObject(parent), locations_(std::move(locations)) {
    api_ = VoskApi::load(locations_.libraryDirs, &engineError_);
}

VoskRecognizer::~VoskRecognizer() {
    if (worker_ != nullptr) {
        QMetaObject::invokeMethod(worker_, &RecognizerWorker::stop, Qt::BlockingQueuedConnection);
        thread_.quit();
        thread_.wait();
    }
}

QString VoskRecognizer::modelPath(const std::string& language) const {
    for (const QString& root : locations_.modelRoots) {
        const QString path = QDir(root).filePath(QString::fromStdString(language));
        if (QFileInfo::exists(QDir(path).filePath(QStringLiteral("am/final.mdl")))) {
            return QDir::toNativeSeparators(QDir(path).absolutePath());
        }
    }
    return {};
}

std::vector<std::string> VoskRecognizer::neededLanguages() const {
    return app::recognitionLanguages(language_);
}

bool VoskRecognizer::available() const {
    if (api_ == nullptr) {
        return false;
    }
    const auto languages = neededLanguages();
    return std::all_of(languages.begin(), languages.end(),
                       [this](const std::string& language) { return !modelPath(language).isEmpty(); });
}

std::string VoskRecognizer::unavailableReason() const {
    if (api_ == nullptr) {
        return engineError_.toStdString();
    }
    for (const auto& language : neededLanguages()) {
        if (modelPath(language).isEmpty()) {
            return "speech model '" + language + "' not found (run scripts/fetch_vosk.ps1), looked in " +
                   locations_.modelRoots.join(QStringLiteral(", ")).toStdString();
        }
    }
    std::lock_guard lock(shared_->mutex);
    return shared_->error;  // a problem of the last start (model, microphone), empty if none
}

std::vector<std::string> VoskRecognizer::inputDevices() const {
    std::vector<std::string> names;
    for (const QAudioDevice& device : QMediaDevices::audioInputs()) {
        names.push_back(device.description().toStdString());
    }
    return names;
}

void VoskRecognizer::ensureWorker() {
    if (worker_ != nullptr) {
        return;
    }
    worker_ = new RecognizerWorker(api_, shared_);
    worker_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
    thread_.start();
}

void VoskRecognizer::setGrammar(const std::vector<std::string>& phrases) {
    setGrammars({{language_, phrases}});
}

void VoskRecognizer::setGrammars(const app::GrammarByLanguage& grammars) {
    {
        std::lock_guard lock(shared_->mutex);
        shared_->grammars = grammars;
    }
    if (worker_ != nullptr) {
        QMetaObject::invokeMethod(worker_, &RecognizerWorker::modeChanged, Qt::QueuedConnection);
    }
}

void VoskRecognizer::setDictation(bool dictation) {
    shared_->dictation = dictation;
    if (worker_ != nullptr) {
        QMetaObject::invokeMethod(worker_, &RecognizerWorker::modeChanged, Qt::QueuedConnection);
    }
}

void VoskRecognizer::start(const std::string& inputDevice) {
    if (!available() || running_) {
        return;
    }
    QAudioDevice device = QMediaDevices::defaultAudioInput();
    if (!inputDevice.empty()) {
        // the exact name (as saved by the settings) first, else the first device whose name contains it
        // (e.g. "C525" for "Microphone (Logi C525 HD WebCam)"), case-insensitive
        const QString wanted = QString::fromStdString(inputDevice);
        const QList<QAudioDevice> inputs = QMediaDevices::audioInputs();
        const auto exact = std::find_if(inputs.begin(), inputs.end(),
                                        [&](const QAudioDevice& d) { return d.description() == wanted; });
        const auto partial = std::find_if(inputs.begin(), inputs.end(), [&](const QAudioDevice& d) {
            return d.description().contains(wanted, Qt::CaseInsensitive);
        });
        if (exact != inputs.end()) {
            device = *exact;
        } else if (partial != inputs.end()) {
            device = *partial;
        } else {
            qWarning().noquote() << "Speech recognition: no audio input device matches" << wanted
                                 << "- using the default one," << device.description();
        }
    }
    ensureWorker();
    running_ = true;
    QMap<QString, QString> models;
    for (const auto& language : neededLanguages()) {
        models.insert(QString::fromStdString(language), modelPath(language));
    }
    const QString voiceLanguage = QString::fromStdString(language_);
    QMetaObject::invokeMethod(
        worker_, [worker = worker_, device, models, voiceLanguage] { worker->start(device, models, voiceLanguage); },
        Qt::QueuedConnection);
}

void VoskRecognizer::startFromSource(QIODevice* source, const QAudioFormat& format) {
    if (!available() || running_) {
        return;
    }
    ensureWorker();
    running_ = true;
    {
        std::lock_guard lock(shared_->sourceMutex);
        shared_->source = source;
    }
    QMap<QString, QString> models;
    for (const auto& language : neededLanguages()) {
        models.insert(QString::fromStdString(language), modelPath(language));
    }
    const QString voiceLanguage = QString::fromStdString(language_);
    QMetaObject::invokeMethod(
        worker_,
        [worker = worker_, source, format, models, voiceLanguage] {
            worker->startFromSource(source, format, models, voiceLanguage);
        },
        Qt::QueuedConnection);
}

void VoskRecognizer::stop() {
    if (!running_) {
        return;
    }
    running_ = false;
    {
        // waits for a read of the source in progress: from here on the worker leaves it alone, its owner may destroy it
        std::lock_guard lock(shared_->sourceMutex);
        shared_->source = nullptr;
    }
    shared_->microphoneProblem = static_cast<int>(app::MicrophoneProblem::None);
    QMetaObject::invokeMethod(worker_, &RecognizerWorker::stop, Qt::QueuedConnection);
}

void VoskRecognizer::setSuspended(bool suspended) {
    shared_->suspended = suspended;
    if (suspended) {
        // what was recognized and not taken yet was said before the mute: it is not for the crew either
        std::lock_guard lock(shared_->mutex);
        shared_->results.clear();
    }
    if (worker_ != nullptr) {
        QMetaObject::invokeMethod(worker_, &RecognizerWorker::suspendedChanged, Qt::QueuedConnection);
    }
}

app::MicrophoneProblem VoskRecognizer::microphoneProblem() const {
    return running_ ? static_cast<app::MicrophoneProblem>(shared_->microphoneProblem.load())
                    : app::MicrophoneProblem::None;
}

std::vector<app::SpeechResult> VoskRecognizer::takeResults() {
    std::lock_guard lock(shared_->mutex);
    return std::exchange(shared_->results, {});
}

}  // namespace vc::infra
