#pragma once

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

#include <QSet>
#include <QString>
#include <QStringList>

#include "application/ports/VoicePort.h"

class QSoundEffect;

namespace vc::infra {

/**
 * Plays the WAV recordings <root>/<voice>/vcrew_<voice>_<snake>.wav with Qt Multimedia.
 * One phrase at a time: play() replaces the current one. Use from the Qt main thread only.
 */
class QtVoicePlayer final : public app::VoicePort {
public:
    explicit QtVoicePlayer(QString voicesRoot);
    ~QtVoicePlayer() override;

    void play(const std::string& voice, const domain::PhraseId& phrase) override;
    [[nodiscard]] std::optional<int> durationMs(const std::string& voice,
                                                const domain::PhraseId& phrase) const override;
    [[nodiscard]] std::optional<std::string> text(const domain::PhraseId& phrase) const override;
    void stop() override;
    void setVolume(double volume) override;

    /** Voices found on disk: the sub folders of the root */
    [[nodiscard]] QStringList availableVoices() const;
    [[nodiscard]] bool hasRecording(const QString& voice, const QString& phrase) const;

    /** "positiveRate" -> "positive_rate", "v1" -> "v_1" (phrase.replace(/([A-Z0-9])/g, '_$1').toLowerCase()) */
    [[nodiscard]] static QString snakeCase(const QString& phrase);
    /** Path of the recording of a phrase */
    [[nodiscard]] QString filePath(const QString& voice, const QString& phrase) const;
    /** Duration of a RIFF/WAVE file in milliseconds, nullopt if missing or not a valid WAV */
    [[nodiscard]] static std::optional<int> wavDurationMs(const QString& path);

private:
    QString root_;
    double volume_ = 1.0;
    std::unique_ptr<QSoundEffect> effect_;
    mutable std::unordered_map<std::string, std::optional<int>> durations_;
    mutable QSet<QString> warned_;
    /** Texts of the phrases, from voices/phrases.json embedded as :/voices/phrases.json */
    std::unordered_map<std::string, std::string> texts_;
};

}  // namespace vc::infra
