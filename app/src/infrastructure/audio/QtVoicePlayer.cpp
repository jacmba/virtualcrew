#include "QtVoicePlayer.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSoundEffect>
#include <QUrl>
#include <QtGlobal>

namespace vc::infra {

namespace {

quint32 readLe32(const QByteArray& data, int pos) {
    return static_cast<quint32>(static_cast<quint8>(data[pos])) |
           (static_cast<quint32>(static_cast<quint8>(data[pos + 1])) << 8) |
           (static_cast<quint32>(static_cast<quint8>(data[pos + 2])) << 16) |
           (static_cast<quint32>(static_cast<quint8>(data[pos + 3])) << 24);
}

}  // namespace

QtVoicePlayer::QtVoicePlayer(QString voicesRoot) : root_(std::move(voicesRoot)) {
    QFile file(QStringLiteral(":/voices/phrases.json"));
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject lines = QJsonDocument::fromJson(file.readAll()).object().value("lines").toObject();
        for (auto it = lines.begin(); it != lines.end(); ++it) {
            const QString text = it.value().toObject().value("text").toString();
            if (!text.isEmpty()) {
                texts_.emplace(it.key().toStdString(), text.toStdString());
            }
        }
    }
}

std::optional<std::string> QtVoicePlayer::text(const domain::PhraseId& phrase) const {
    const auto found = texts_.find(phrase);
    if (found == texts_.end()) {
        return std::nullopt;
    }
    return found->second;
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

QString QtVoicePlayer::filePath(const QString& voice, const QString& phrase) const {
    return QDir(root_).filePath(voice + "/vcrew_" + voice + "_" + snakeCase(phrase) + ".wav");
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

bool QtVoicePlayer::hasRecording(const QString& voice, const QString& phrase) const {
    return QFileInfo::exists(filePath(voice, phrase));
}

QStringList QtVoicePlayer::availableVoices() const {
    return QDir(root_).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

std::optional<int> QtVoicePlayer::durationMs(const std::string& voice, const domain::PhraseId& phrase) const {
    const std::string key = voice + '/' + phrase;
    if (const auto it = durations_.find(key); it != durations_.end()) {
        return it->second;
    }
    const QString path = filePath(QString::fromStdString(voice), QString::fromStdString(phrase));
    const std::optional<int> duration = wavDurationMs(path);
    if (!duration && !warned_.contains(path)) {
        warned_.insert(path);
        qWarning().noquote() << "Missing or invalid voice recording:" << path;
    }
    durations_[key] = duration;
    return duration;
}

void QtVoicePlayer::play(const std::string& voice, const domain::PhraseId& phrase) {
    if (!durationMs(voice, phrase)) {
        return;  // missing recording, already logged
    }
    if (!effect_) {
        effect_ = std::make_unique<QSoundEffect>();
    }
    effect_->stop();
    effect_->setVolume(static_cast<float>(volume_));
    effect_->setSource(QUrl::fromLocalFile(filePath(QString::fromStdString(voice), QString::fromStdString(phrase))));
    effect_->play();
}

void QtVoicePlayer::stop() {
    if (effect_) {
        effect_->stop();
    }
}

void QtVoicePlayer::setVolume(double volume) {
    volume_ = qBound(0.0, volume, 1.0);
    if (effect_) {
        effect_->setVolume(static_cast<float>(volume_));
    }
}

}  // namespace vc::infra
