#pragma once

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <QSet>
#include <QString>
#include <QStringList>

#include "application/VoiceLanguage.h"
#include "application/ports/VoicePort.h"

class QSoundEffect;
class QTimer;

namespace vc::infra {

/**
 * Plays the WAV recordings <root>/<language>/<voice>/vcrew_<voice>_<snake>.wav with Qt Multimedia.
 * A language is a folder of the root that contains a phrases.json; setLanguage() switches to it (falls back to "en"
 * when it is not there). One phrase at a time: play() replaces the current one. Use from the Qt main thread only.
 *
 * Bilingual PAs: a catalogue with "bilingualPa": true (a non-English language, e.g. Spanish) plays every cabin line
 * ("channel": "pa") in the language and then, after BILINGUAL_GAP_MS, the English recording of the same line in the
 * same voice (<root>/en/<voice>/...). durationMs() of such a line is the total of both parts. If the English recording
 * is missing only the language one is played.
 */
class QtVoicePlayer final : public app::VoicePort {
public:
    /** Pause between a PA in the language and its English repetition, in milliseconds */
    static constexpr int BILINGUAL_GAP_MS = 800;

    explicit QtVoicePlayer(QString voicesRoot, const std::string& language = app::DEFAULT_VOICE_LANGUAGE);
    ~QtVoicePlayer() override;

    void play(const std::string& voice, const domain::PhraseId& phrase) override;
    void playCabin(const std::string& voice, const domain::PhraseId& phrase) override;
    [[nodiscard]] std::optional<int> durationMs(const std::string& voice,
                                                const domain::PhraseId& phrase) const override;
    [[nodiscard]] std::optional<std::string> text(const domain::PhraseId& phrase) const override;
    /** The "recognize" of the line (the English checklists of the Spanish voice), else the language in use */
    [[nodiscard]] std::string recognitionLanguage(const domain::PhraseId& phrase) const override;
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
    /** Path of the English recording played after a PA line (bilingual PAs), empty if there is none */
    [[nodiscard]] QString englishFollowUp(const QString& voice, const QString& phrase) const;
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
    /** Duration of the recording of the voice itself (or the estimate), without the English repetition */
    [[nodiscard]] std::optional<int> ownDurationMs(const std::string& voice, const domain::PhraseId& phrase) const;
    void playOn(std::unique_ptr<QSoundEffect>& effect, double volume, const std::string& voice,
                const domain::PhraseId& phrase);
    void playFile(std::unique_ptr<QSoundEffect>& effect, double volume, const QString& path);

    QString root_;
    QString language_;
    double volume_ = 1.0;
    double cabinVolume_ = 0.6;
    std::unique_ptr<QSoundEffect> effect_;
    std::unique_ptr<QSoundEffect> cabinEffect_;
    /** Starts the English repetition of a PA */
    std::unique_ptr<QTimer> followUpTimer_;
    QString pendingFollowUp_;
    mutable std::unordered_map<std::string, std::optional<int>> durations_;
    mutable QSet<QString> warned_;
    /** Cabin PA lines that are repeated in English ("bilingualPa" catalogue, not English) */
    std::unordered_set<std::string> bilingualPa_;
    /** Texts of the phrases of the language: <root>/<language>/phrases.json, or the embedded English catalogue */
    std::unordered_map<std::string, std::string> texts_;
    /** Lines whose speech recognition language is not the one of the catalogue ("recognize") */
    std::unordered_map<std::string, std::string> recognize_;
    /** Duration of the sound effects in milliseconds (voices/common/effects.json) */
    std::unordered_map<std::string, int> effectDurations_;
};

}  // namespace vc::infra
