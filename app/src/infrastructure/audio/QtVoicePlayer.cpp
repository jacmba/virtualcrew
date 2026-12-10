#include "QtVoicePlayer.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSoundEffect>
#include <QTimer>
#include <QUrl>
#include <QtGlobal>

#include <algorithm>

namespace vc::infra {

namespace {

quint32 readLe32(const QByteArray& data, int pos) {
    return static_cast<quint32>(static_cast<quint8>(data[pos])) |
           (static_cast<quint32>(static_cast<quint8>(data[pos + 1])) << 8) |
           (static_cast<quint32>(static_cast<quint8>(data[pos + 2])) << 16) |
           (static_cast<quint32>(static_cast<quint8>(data[pos + 3])) << 24);
}

}  // namespace

QtVoicePlayer::QtVoicePlayer(QString voicesRoot, const std::string& language) : root_(std::move(voicesRoot)) {
    setLanguage(language);
}

void QtVoicePlayer::setLanguage(const std::string& language) {
    const QString resolved = resolveLanguage(root_, QString::fromStdString(language));
    if (resolved == language_) {
        return;
    }
    language_ = resolved;
    if (followUpTimer_) {
        followUpTimer_->stop();
    }
    durations_.clear();
    warned_.clear();
    loadTexts();
}

void QtVoicePlayer::loadTexts() {
    texts_.clear();
    recognize_.clear();
    bilingualPa_.clear();
    effectDurations_.clear();
    QFile file(QDir(root_).filePath(language_ + "/phrases.json"));
    if (!file.exists()) {
        file.setFileName(QStringLiteral(":/voices/en/phrases.json"));  // embedded English catalogue
    }
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject catalogue = QJsonDocument::fromJson(file.readAll()).object();
        const QJsonObject lines = catalogue.value("lines").toObject();
        const bool bilingual = catalogue.value("bilingualPa").toBool() && language_ != QLatin1String(app::DEFAULT_VOICE_LANGUAGE);
        for (auto it = lines.begin(); it != lines.end(); ++it) {
            const QJsonObject line = it.value().toObject();
            const QString text = line.value("text").toString();
            if (!text.isEmpty()) {
                texts_.emplace(it.key().toStdString(), text.toStdString());
            }
            if (const QString recognize = line.value("recognize").toString(); !recognize.isEmpty()) {
                recognize_.emplace(it.key().toStdString(), recognize.toStdString());
            }
            if (bilingual && line.value("channel").toString() == QLatin1String("pa")) {
                bilingualPa_.insert(it.key().toStdString());
            }
        }
    }
    // the sound effects do not depend on the language: voices/common/effects.json describes them
    QJsonObject effects;
    if (QFile common(QDir(root_).filePath(QStringLiteral("common/effects.json"))); common.open(QIODevice::ReadOnly)) {
        effects = QJsonDocument::fromJson(common.readAll()).object().value("effects").toObject();
    }
    for (auto it = effects.begin(); it != effects.end(); ++it) {
        const double seconds = it.value().toObject().value("durationSeconds").toDouble();
        if (seconds > 0.0) {
            effectDurations_.emplace(it.key().toStdString(), static_cast<int>(seconds * 1000.0 + 0.5));
        }
    }
}

QString QtVoicePlayer::resolveLanguage(const QString& voicesRoot, const QString& language) {
    if (!language.isEmpty() && QFileInfo::exists(QDir(voicesRoot).filePath(language + "/phrases.json"))) {
        return language;
    }
    return QString::fromLatin1(app::DEFAULT_VOICE_LANGUAGE);
}

std::optional<std::string> QtVoicePlayer::text(const domain::PhraseId& phrase) const {
    const auto found = texts_.find(phrase);
    if (found == texts_.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::string QtVoicePlayer::recognitionLanguage(const domain::PhraseId& phrase) const {
    const auto found = recognize_.find(phrase);
    return found != recognize_.end() ? found->second : language_.toStdString();
}

QtVoicePlayer::~QtVoicePlayer() = default;

QString QtVoicePlayer::snakeCase(const QString& phrase) {
    QString out;
    out.reserve(phrase.size() + 4);
    for (const QChar c : phrase) {
        if ((c >= u'A' && c <= u'Z') || (c >= u'0' && c <= u'9')) {
            out += u'_';
        }
        out += c;
    }
    return out.toLower();
}

namespace {

/** Folders of voices that are not a pilot's: the flight attendant (two variants) and the dispatcher */
bool isNonPilotVoice(const QString& voice) {
    return voice.startsWith(QLatin1String("attendant")) || voice == QLatin1String("dispatcher");
}

}  // namespace

QString QtVoicePlayer::filePath(const QString& voice, const QString& phrase) const {
    const QString path = filePath(root_, language_, voice, phrase);
    // a flight attendant line not recorded in the chosen voice yet is played with the other one
    if (voice.startsWith(QLatin1String("attendant-")) && !QFileInfo::exists(path)) {
        const QString other = voice == QLatin1String("attendant-male") ? QStringLiteral("attendant-female")
                                                                        : QStringLiteral("attendant-male");
        if (const QString fallback = filePath(root_, language_, other, phrase); QFileInfo::exists(fallback)) {
            return fallback;
        }
    }
    return path;
}

QString QtVoicePlayer::filePath(const QString& voicesRoot, const QString& language, const QString& voice,
                                const QString& phrase) {
    if (voice == QLatin1String(app::EFFECTS_VOICE)) {
        return QDir(voicesRoot).filePath("common/effects/vcrew_effect_" + snakeCase(phrase) + ".wav");
    }
    return QDir(voicesRoot).filePath(language + "/" + voice + "/vcrew_" + voice + "_" + snakeCase(phrase) + ".wav");
}

std::optional<int> QtVoicePlayer::wavDurationMs(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const QByteArray head = file.read(12);
    if (head.size() < 12 || !head.startsWith("RIFF") || head.mid(8, 4) != "WAVE") {
        return std::nullopt;
    }

    quint32 byteRate = 0;
    while (true) {
        const QByteArray chunk = file.read(8);
        if (chunk.size() < 8) {
            return std::nullopt;
        }
        const quint32 size = readLe32(chunk, 4);
        const qint64 padded = static_cast<qint64>(size) + (size % 2);
        const QByteArray id = chunk.left(4);
        if (id == "fmt ") {
            const QByteArray fmt = file.read(size);
            if (fmt.size() < 12) {
                return std::nullopt;
            }
            byteRate = readLe32(fmt, 8);  // after format tag (2), channels (2), sample rate (4)
            if (size % 2 != 0) {
                file.skip(1);
            }
        } else if (id == "data") {
            if (byteRate == 0) {
                return std::nullopt;
            }
            // A streamed file may have a bogus size: clamp to what is really there
            const qint64 available = file.size() - file.pos();
            const qint64 bytes = qMin<qint64>(size, available);
            return static_cast<int>(bytes * 1000 / byteRate);
        } else if (!file.seek(file.pos() + padded)) {
            return std::nullopt;
        }
    }
}

QString QtVoicePlayer::englishFollowUp(const QString& voice, const QString& phrase) const {
    if (!bilingualPa_.contains(phrase.toStdString())) {
        return {};
    }
    const QString path = filePath(root_, QString::fromLatin1(app::DEFAULT_VOICE_LANGUAGE), voice, phrase);
    return wavDurationMs(path) ? path : QString();
}

bool QtVoicePlayer::hasRecording(const QString& voice, const QString& phrase) const {
    return QFileInfo::exists(filePath(voice, phrase));
}

QStringList QtVoicePlayer::availableVoices() const {
    QStringList voices = QDir(QDir(root_).filePath(language_)).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    voices.erase(std::remove_if(voices.begin(), voices.end(),
                                [](const QString& voice) { return isNonPilotVoice(voice); }),
                 voices.end());
    return voices;
}

std::vector<app::VoiceLanguage> QtVoicePlayer::availableLanguages() const {
    return availableLanguages(root_);
}

std::vector<app::VoiceLanguage> QtVoicePlayer::availableLanguages(const QString& voicesRoot) {
    std::vector<app::VoiceLanguage> languages;
    const QDir root(voicesRoot);
    for (const QString& code : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile catalogue(root.filePath(code + "/phrases.json"));
        if (!catalogue.open(QIODevice::ReadOnly)) {
            continue;
        }
        app::VoiceLanguage language;
        language.code = code.toStdString();
        QString name = QJsonDocument::fromJson(catalogue.readAll())
                           .object()
                           .value("language")
                           .toObject()
                           .value("name")
                           .toString();
        if (name.isEmpty()) {
            const QLocale locale(code);
            name = locale.language() == QLocale::C ? code : locale.nativeLanguageName();
        }
        language.name = name.toStdString();
        for (const QString& voice : QDir(root.filePath(code)).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (!isNonPilotVoice(voice)) {  // the flight attendant and the dispatcher are not pilot voices
                language.voices.push_back(voice.toStdString());
            }
        }
        languages.push_back(std::move(language));
    }
    return languages;
}

std::optional<int> QtVoicePlayer::durationMs(const std::string& voice, const domain::PhraseId& phrase) const {
    std::optional<int> duration = ownDurationMs(voice, phrase);
    if (duration) {
        if (const QString english = englishFollowUp(QString::fromStdString(voice), QString::fromStdString(phrase));
            !english.isEmpty()) {
            duration = *duration + BILINGUAL_GAP_MS + wavDurationMs(english).value_or(0);
        }
    }
    return duration;
}

std::optional<int> QtVoicePlayer::ownDurationMs(const std::string& voice, const domain::PhraseId& phrase) const {
    const std::string key = voice + '/' + phrase;
    if (const auto it = durations_.find(key); it != durations_.end()) {
        return it->second;
    }
    const QString path = filePath(QString::fromStdString(voice), QString::fromStdString(phrase));
    std::optional<int> duration = wavDurationMs(path);
    if (!duration) {
        // not recorded (yet): silent, as long as the text takes to be read, so the crew keeps its timing
        if (voice == app::EFFECTS_VOICE) {
            if (const auto effect = effectDurations_.find(phrase); effect != effectDurations_.end()) {
                duration = effect->second;
            }
        } else if (const auto text = texts_.find(phrase); text != texts_.end()) {
            duration = app::estimatedSpeechMs(text->second);
        }
        if (!warned_.contains(path)) {
            warned_.insert(path);
            const QString note = duration ? "(silent, estimated " + QString::number(*duration) + " ms)" : QString();
            qWarning().noquote() << "Missing or invalid voice recording:" << path << note;
        }
    }
    durations_[key] = duration;
    return duration;
}

void QtVoicePlayer::playOn(std::unique_ptr<QSoundEffect>& effect, double volume, const std::string& voice,
                           const domain::PhraseId& phrase) {
    const QString path = filePath(QString::fromStdString(voice), QString::fromStdString(phrase));
    if (!ownDurationMs(voice, phrase) || !QFileInfo::exists(path)) {
        if (effect) {
            effect->stop();
        }
        return;  // missing recording, already logged: silent
    }
    playFile(effect, volume, path);
}

void QtVoicePlayer::playFile(std::unique_ptr<QSoundEffect>& effect, double volume, const QString& path) {
    if (!effect) {
        effect = std::make_unique<QSoundEffect>();
    }
    effect->stop();
    effect->setVolume(static_cast<float>(volume));
    effect->setSource(QUrl::fromLocalFile(path));
    effect->play();
}

void QtVoicePlayer::play(const std::string& voice, const domain::PhraseId& phrase) {
    playOn(effect_, volume_, voice, phrase);
}

void QtVoicePlayer::playCabin(const std::string& voice, const domain::PhraseId& phrase) {
    if (followUpTimer_) {
        followUpTimer_->stop();
    }
    playOn(cabinEffect_, volume_ * cabinVolume_, voice, phrase);
    // bilingual PA: the same line in English after the one in the language
    const QString english = englishFollowUp(QString::fromStdString(voice), QString::fromStdString(phrase));
    if (english.isEmpty()) {
        return;
    }
    if (!followUpTimer_) {
        followUpTimer_ = std::make_unique<QTimer>();
        followUpTimer_->setSingleShot(true);
        QObject::connect(followUpTimer_.get(), &QTimer::timeout, followUpTimer_.get(),
                         [this] { playFile(cabinEffect_, volume_ * cabinVolume_, pendingFollowUp_); });
    }
    pendingFollowUp_ = english;
    followUpTimer_->start(ownDurationMs(voice, phrase).value_or(0) + BILINGUAL_GAP_MS);
}

void QtVoicePlayer::stop() {
    if (followUpTimer_) {
        followUpTimer_->stop();
    }
    if (effect_) {
        effect_->stop();
    }
    if (cabinEffect_) {
        cabinEffect_->stop();
    }
}

void QtVoicePlayer::setVolume(double volume) {
    volume_ = qBound(0.0, volume, 1.0);
    if (effect_) {
        effect_->setVolume(static_cast<float>(volume_));
    }
    if (cabinEffect_) {
        cabinEffect_->setVolume(static_cast<float>(volume_ * cabinVolume_));
    }
}

void QtVoicePlayer::setCabinVolume(double volume) {
    cabinVolume_ = qBound(0.0, volume, 1.0);
    if (cabinEffect_) {
        cabinEffect_->setVolume(static_cast<float>(volume_ * cabinVolume_));
    }
}

}  // namespace vc::infra
