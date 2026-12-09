#pragma once

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <QSet>
#include <QString>
#include <QStringList>

#include "application/VoiceLanguage.h"
#include "application/ports/VoicePort.h"

class QSoundEffect;

namespace vc::infra {

/**
 * Plays the WAV recordings <root>/<language>/<voice>/vcrew_<voice>_<snake>.wav with Qt Multimedia.
 * A language is a folder of the root that contains a phrases.json; setLanguage() switches to it (falls back to "en"
 * when it is not there). One phrase at a time: play() replaces the current one. Use from the Qt main thread only.
 */
class QtVoicePlayer final : public app::VoicePort {
public:
    explicit QtVoicePlayer(QString voicesRoot, const std::string& language = app::DEFAULT_VOICE_LANGUAGE);
    ~QtVoicePlayer() override;

    void play(const std::string& voice, const domain::PhraseId& phrase) override;
    void playCabin(const std::string& voice, const domain::PhraseId& phrase) override;
    [[nodiscard]] std::optional<int> durationMs(const std::string& voice,
                                                const domain::PhraseId& phrase) const override;
    [[nodiscard]] std::optional<std::string> text(const domain::PhraseId& phrase) const override;
    void stop() override;
    void setVolume(double volume) override;
    void setCabinVolume(double volume) override;
    void setLanguage(const std::string& language) override;

    /** Language in use (the requested one, or "en" if it is not available) */
    [[nodiscard]] QString language() const { return language_; }
    /** Voices found on disk for the language in use: the sub folders of <root>/<language> */
    [[nodiscard]] QStringList availableVoices() const;
    /** Languages found in the root (folders with a phrases.json), sorted by code, with their voices */
    [[nodiscard]] std::vector<app::VoiceLanguage> availableLanguages() const;
    [[nodiscard]] static std::vector<app::VoiceLanguage> availableLanguages(const QString& voicesRoot);
    /** The language itself if <root>/<language>/phrases.json exists, otherwise "en" */
    [[nodiscard]] static QString resolveLanguage(const QString& voicesRoot, const QString& language);
    [[nodiscard]] bool hasRecording(const QString& voice, const QString& phrase) const;

    /** "positiveRate" -> "positive_rate", "v1" -> "v_1" (phrase.replace(/([A-Z0-9])/g, '_$1').toLowerCase()) */
    [[nodiscard]] static QString snakeCase(const QString& phrase);
    /** Path of the recording of a phrase in the language in use */
    [[nodiscard]] QString filePath(const QString& voice, const QString& phrase) const;
    /** <root>/<language>/<voice>/vcrew_<voice>_<snake>.wav */
    [[nodiscard]] static QString filePath(const QString& voicesRoot, const QString& language, const QString& voice,
                                          const QString& phrase);
    /** Duration of a RIFF/WAVE file in milliseconds, nullopt if missing or not a valid WAV */
    [[nodiscard]] static std::optional<int> wavDurationMs(const QString& path);

private:
    void loadTexts();
    void playOn(std::unique_ptr<QSoundEffect>& effect, double volume, const std::string& voice,
                const domain::PhraseId& phrase);

    QString root_;
    QString language_;
    double volume_ = 1.0;
    double cabinVolume_ = 0.6;
    std::unique_ptr<QSoundEffect> effect_;
    std::unique_ptr<QSoundEffect> cabinEffect_;
    mutable std::unordered_map<std::string, std::optional<int>> durations_;
    mutable QSet<QString> warned_;
    /** Texts of the phrases of the language: <root>/<language>/phrases.json, or the embedded English catalogue */
    std::unordered_map<std::string, std::string> texts_;
    /** Duration of the sound effects in milliseconds ("effects" section of the catalogue) */
    std::unordered_map<std::string, int> effectDurations_;
};

}  // namespace vc::infra
