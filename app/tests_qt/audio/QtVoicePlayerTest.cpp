#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "infrastructure/audio/QtVoicePlayer.h"

using vc::infra::QtVoicePlayer;

namespace {

void put32(QByteArray& b, quint32 v) {
    for (int i = 0; i < 4; ++i) b.append(static_cast<char>((v >> (8 * i)) & 0xFF));
}
void put16(QByteArray& b, quint16 v) {
    b.append(static_cast<char>(v & 0xFF));
    b.append(static_cast<char>(v >> 8));
}

/** Mono 16 bit WAV with an unknown odd sized chunk (padded) before fmt */
QByteArray makeWav(quint32 sampleRate, quint32 dataBytes) {
    QByteArray b;
    b.append("RIFF");
    put32(b, 0);
    b.append("WAVE");
    b.append("LIST");
    put32(b, 3);
    b.append("abc");
    b.append('\0');  // padding
    b.append("fmt ");
    put32(b, 16);
    put16(b, 1);
    put16(b, 1);
    put32(b, sampleRate);
    put32(b, sampleRate * 2);
    put16(b, 2);
    put16(b, 16);
    b.append("data");
    put32(b, dataBytes);
    b.append(QByteArray(static_cast<qsizetype>(dataBytes), '\0'));
    return b;
}

/** A voices folder: <root>/<lang>/phrases.json and <root>/<lang>/<voice>/ folders; the name is optional */
void makeLanguage(const QDir& root, const QString& lang, const QStringList& voices, const QString& name = {},
                  const QString& phrase = "Hello.") {
    ASSERT_TRUE(root.mkpath(lang));
    for (const QString& voice : voices) {
        ASSERT_TRUE(root.mkpath(lang + "/" + voice));
    }
    QFile catalogue(root.filePath(lang + "/phrases.json"));
    ASSERT_TRUE(catalogue.open(QIODevice::WriteOnly));
    const QString languageJson = name.isEmpty() ? QString() : QString(R"("language":{"code":"%1","name":"%2"},)").arg(lang, name);
    catalogue.write(QString(R"({%1"lines":{"hello":{"text":"%2"}}})").arg(languageJson, phrase).toUtf8());
}

void makeRecording(const QString& path, quint32 sampleRate, quint32 dataBytes) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(makeWav(sampleRate, dataBytes));
}

}  // namespace

TEST(QtVoicePlayer, SnakeCaseConvertsPhraseIds) {
    EXPECT_EQ(QtVoicePlayer::snakeCase("positiveRate"), "positive_rate");
    EXPECT_EQ(QtVoicePlayer::snakeCase("v1"), "v_1");
    EXPECT_EQ(QtVoicePlayer::snakeCase("flapsOne"), "flaps_one");
    EXPECT_EQ(QtVoicePlayer::snakeCase("rotate"), "rotate");
}

TEST(QtVoicePlayer, BuildsFilePathPerLanguage) {
    QtVoicePlayer player("C:/voices");  // no such folder: English
    EXPECT_EQ(player.language(), "en");
    EXPECT_EQ(player.filePath("male", "positiveRate"), "C:/voices/en/male/vcrew_male_positive_rate.wav");
    EXPECT_EQ(QtVoicePlayer::filePath("C:/voices", "es", "female", "flapsOne"),
              "C:/voices/es/female/vcrew_female_flaps_one.wav");
}

TEST(QtVoicePlayer, ParsesWavDurationAndReportsMissing) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    makeLanguage(QDir(dir.path()), "en", {"male"});
    makeRecording(dir.filePath("en/male/vcrew_male_positive_rate.wav"), 22050, 22050 * 2 * 3 / 2);  // 1.5 s

    QtVoicePlayer player(dir.path());
    EXPECT_EQ(player.durationMs("male", "positiveRate"), 1500);
    EXPECT_EQ(player.durationMs("male", "positiveRate"), 1500);  // cached
    EXPECT_TRUE(player.hasRecording("male", "positiveRate"));
    EXPECT_FALSE(player.hasRecording("male", "rotate"));
    EXPECT_FALSE(player.durationMs("male", "rotate").has_value());
    EXPECT_EQ(player.availableVoices(), QStringList{"male"});
}

TEST(QtVoicePlayer, DiscoversLanguagesWithACatalogue) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QDir root(dir.path());
    makeLanguage(root, "en", {"male", "female"}, "English");
    makeLanguage(root, "es", {"male"}, "Español");
    makeLanguage(root, "fr", {"female"});          // no name: the name of the locale
    ASSERT_TRUE(root.mkpath("de/male"));            // no phrases.json: not a language
    ASSERT_TRUE(root.mkpath("build"));

    const auto languages = QtVoicePlayer::availableLanguages(dir.path());
    ASSERT_EQ(languages.size(), 3u);
    EXPECT_EQ(languages[0].code, "en");
    EXPECT_EQ(languages[0].name, "English");
    EXPECT_EQ(languages[0].voices, (std::vector<std::string>{"female", "male"}));
    EXPECT_EQ(languages[1].code, "es");
    EXPECT_EQ(QString::fromStdString(languages[1].name), QString::fromUtf8("Español"));
    EXPECT_EQ(languages[1].voices, (std::vector<std::string>{"male"}));
    EXPECT_EQ(languages[2].code, "fr");
    EXPECT_FALSE(languages[2].name.empty());

    EXPECT_TRUE(QtVoicePlayer::availableLanguages(dir.filePath("missing")).empty());
}

TEST(QtVoicePlayer, SwitchesLanguageAndFallsBackToEnglish) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QDir root(dir.path());
    makeLanguage(root, "en", {"male"}, "English", "Hello.");
    makeLanguage(root, "es", {"male", "female"}, "Español", "Hola.");
    makeRecording(dir.filePath("en/male/vcrew_male_hello.wav"), 22050, 22050 * 2);       // 1 s
    makeRecording(dir.filePath("es/male/vcrew_male_hello.wav"), 22050, 22050 * 2 * 2);   // 2 s

    QtVoicePlayer player(dir.path(), "es");
    EXPECT_EQ(player.language(), "es");
    EXPECT_EQ(player.filePath("male", "hello"), root.filePath("es/male/vcrew_male_hello.wav"));
    EXPECT_EQ(player.durationMs("male", "hello"), 2000);
    EXPECT_EQ(player.text("hello"), "Hola.");
    EXPECT_EQ(player.availableVoices(), (QStringList{"female", "male"}));

    player.setLanguage("en");  // the cached durations of Spanish must not leak
    EXPECT_EQ(player.language(), "en");
    EXPECT_EQ(player.durationMs("male", "hello"), 1000);
    EXPECT_EQ(player.text("hello"), "Hello.");
    EXPECT_EQ(player.availableVoices(), QStringList{"male"});

    player.setLanguage("es");
    EXPECT_EQ(player.durationMs("male", "hello"), 2000);

    player.setLanguage("xx");  // not installed
    EXPECT_EQ(player.language(), "en");
    EXPECT_EQ(player.durationMs("male", "hello"), 1000);
    player.setLanguage("");
    EXPECT_EQ(player.language(), "en");

    EXPECT_EQ(QtVoicePlayer::resolveLanguage(dir.path(), "es"), "es");
    EXPECT_EQ(QtVoicePlayer::resolveLanguage(dir.path(), "de"), "en");
    EXPECT_EQ(QtVoicePlayer(dir.path(), "de").language(), "en");
}

TEST(QtVoicePlayer, RejectsInvalidFile) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QFile file(dir.filePath("bad.wav"));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("not a wav file at all");
    file.close();
    EXPECT_FALSE(QtVoicePlayer::wavDurationMs(dir.filePath("bad.wav")).has_value());
    EXPECT_FALSE(QtVoicePlayer::wavDurationMs(dir.filePath("missing.wav")).has_value());
}

TEST(QtVoicePlayer, ReadsRealRecordingIfPresent) {
    QtVoicePlayer player(QStringLiteral(VC_VOICES_DIR));
    if (!player.hasRecording("male", "v1")) {
        GTEST_SKIP() << "voice pack not available";
    }
    const auto duration = player.durationMs("male", "v1");
    ASSERT_TRUE(duration.has_value());
    EXPECT_GT(*duration, 200);
    EXPECT_LT(*duration, 5000);
}

TEST(QtVoicePlayer, MissingRecordingIsSilentAndLastsAsLongAsItsTextTakesToBeRead) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    // 20 words: 8 s at 150 words per minute
    makeLanguage(QDir(dir.path()), "en", {"male", "attendant-female"}, "English",
                 "one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen "
                 "seventeen eighteen nineteen twenty");
    QtVoicePlayer player(dir.path());
    EXPECT_EQ(player.durationMs("attendant-female", "hello"), 8000);
    EXPECT_FALSE(player.hasRecording("attendant-female", "hello"));
    player.playCabin("attendant-female", "hello");  // silent, no crash
    player.play("attendant-female", "hello");
    EXPECT_FALSE(player.durationMs("male", "unknownPhrase").has_value());  // not in the catalogue

    // once recorded (and the cache cleared by a language switch) the recording gives the duration
    makeRecording(dir.filePath("en/attendant-female/vcrew_attendant-female_hello.wav"), 22050, 22050 * 2);
    player.setLanguage("xx");
    player.setLanguage("en");
    EXPECT_EQ(player.durationMs("attendant-female", "hello"), 8000);  // same language: cache kept
}

TEST(QtVoicePlayer, SoundEffectsAreLanguageIndependentAndTakeTheirDurationFromTheCommonCatalogue) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QDir root(dir.path());
    ASSERT_TRUE(root.mkpath("en"));
    ASSERT_TRUE(root.mkpath("es/male"));
    ASSERT_TRUE(root.mkpath("common/effects"));
    QFile en(root.filePath("en/phrases.json"));
    ASSERT_TRUE(en.open(QIODevice::WriteOnly));
    en.write(R"({"lines":{"hello":{"text":"Hello."}}})");
    en.close();
    QFile es(root.filePath("es/phrases.json"));  // no "effects" section in any language catalogue
    ASSERT_TRUE(es.open(QIODevice::WriteOnly));
    es.write(R"({"lines":{"hello":{"text":"Hola."}}})");
    es.close();
    QFile common(root.filePath("common/effects.json"));
    ASSERT_TRUE(common.open(QIODevice::WriteOnly));
    common.write(R"({"effects":{"doorKnock":{"prompt":"two knocks","durationSeconds":2.0}}})");
    common.close();

    EXPECT_EQ(QtVoicePlayer::filePath(dir.path(), "es", "effects", "doorKnock"),
              root.filePath("common/effects/vcrew_effect_door_knock.wav"));
    QtVoicePlayer player(dir.path(), "es");
    EXPECT_EQ(player.durationMs("effects", "doorKnock"), 2000);  // missing file: the common catalogue says 2 s
    EXPECT_FALSE(player.durationMs("effects", "paChime").has_value());

    makeRecording(dir.filePath("common/effects/vcrew_effect_door_knock.wav"), 22050, 22050 * 2 * 3 / 2);  // 1.5 s
    QtVoicePlayer recorded(dir.path(), "en");
    EXPECT_EQ(recorded.durationMs("effects", "doorKnock"), 1500);
    QtVoicePlayer spanish(dir.path(), "es");
    EXPECT_EQ(spanish.durationMs("effects", "doorKnock"), 1500);  // the same effect in every language
}

TEST(QtVoicePlayer, AFlightAttendantLineNotRecordedInTheChosenVoiceUsesTheOtherOne) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    makeLanguage(QDir(dir.path()), "en", {"attendant-female", "attendant-male"}, "English");
    makeRecording(dir.filePath("en/attendant-female/vcrew_attendant-female_hello.wav"), 22050, 22050 * 2);  // 1 s
    QtVoicePlayer player(dir.path());
    EXPECT_EQ(player.durationMs("attendant-male", "hello"), 1000);
    EXPECT_TRUE(player.hasRecording("attendant-male", "hello"));

    makeRecording(dir.filePath("en/attendant-male/vcrew_attendant-male_hello.wav"), 22050, 22050 * 4);  // 2 s
    QtVoicePlayer recorded(dir.path());
    EXPECT_EQ(recorded.durationMs("attendant-male", "hello"), 2000);  // its own recording first
}

TEST(QtVoicePlayer, TheFlightAttendantAndTheDispatcherAreNotOfferedAsPilotVoices) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    makeLanguage(QDir(dir.path()), "en", {"male", "female", "attendant-female", "attendant-male", "dispatcher"}, "English");
    QtVoicePlayer player(dir.path());
    EXPECT_EQ(player.availableVoices(), (QStringList{"female", "male"}));
    EXPECT_EQ(QtVoicePlayer::availableLanguages(dir.path())[0].voices, (std::vector<std::string>{"female", "male"}));
}

namespace {

/** A language with a PA line, an interphone line and a cockpit line; "bilingual" sets "bilingualPa" */
void makePaLanguage(const QDir& root, const QString& lang, bool bilingual) {
    ASSERT_TRUE(root.mkpath(lang + "/attendant-female"));
    QFile catalogue(root.filePath(lang + "/phrases.json"));
    ASSERT_TRUE(catalogue.open(QIODevice::WriteOnly));
    catalogue.write(QString(R"({"language":{"code":"%1","name":"%1"},%2"lines":{
        "paLine":{"text":"Hola a todos.","speaker":"attendant","channel":"pa"},
        "interphoneLine":{"text":"Comandante.","speaker":"attendant","channel":"interphone"},
        "plain":{"text":"Hola."}}})")
                        .arg(lang, bilingual ? R"("bilingualPa":true,)" : "")
                        .toUtf8());
}

}  // namespace

TEST(QtVoicePlayer, BilingualPaIsFollowedByTheEnglishRecordingOfTheSameVoiceAndCountsBothParts) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QDir root(dir.path());
    makePaLanguage(root, "en", false);
    ASSERT_TRUE(root.mkpath("en/attendant-male"));
    makePaLanguage(root, "es", true);
    ASSERT_TRUE(root.mkpath("es/attendant-male"));
    makeRecording(dir.filePath("es/attendant-female/vcrew_attendant-female_pa_line.wav"), 22050, 22050 * 2 * 2);  // 2 s
    makeRecording(dir.filePath("en/attendant-female/vcrew_attendant-female_pa_line.wav"), 22050, 22050 * 2 * 3 / 2);  // 1.5 s
    makeRecording(dir.filePath("es/attendant-male/vcrew_attendant-male_pa_line.wav"), 22050, 22050 * 2);  // 1 s
    makeRecording(dir.filePath("en/attendant-female/vcrew_attendant-female_interphone_line.wav"), 22050, 22050 * 2);
    makeRecording(dir.filePath("es/attendant-female/vcrew_attendant-female_interphone_line.wav"), 22050, 22050 * 2);

    QtVoicePlayer player(dir.path(), "es");
    EXPECT_EQ(player.englishFollowUp("attendant-female", "paLine"),
              root.filePath("en/attendant-female/vcrew_attendant-female_pa_line.wav"));
    EXPECT_EQ(player.durationMs("attendant-female", "paLine"), 2000 + QtVoicePlayer::BILINGUAL_GAP_MS + 1500);
    // the other variant has no English recording: only the Spanish one
    EXPECT_TRUE(player.englishFollowUp("attendant-male", "paLine").isEmpty());
    EXPECT_EQ(player.durationMs("attendant-male", "paLine"), 1000);
    // only the PA lines are repeated
    EXPECT_TRUE(player.englishFollowUp("attendant-female", "interphoneLine").isEmpty());
    EXPECT_EQ(player.durationMs("attendant-female", "interphoneLine"), 1000);

    QtVoicePlayer english(dir.path(), "en");  // English is never repeated
    EXPECT_TRUE(english.englishFollowUp("attendant-female", "paLine").isEmpty());

    // an English recording of the missing Spanish one still counts: silent first part (estimated), then English
    QFile::remove(dir.filePath("es/attendant-female/vcrew_attendant-female_pa_line.wav"));
    QtVoicePlayer silent(dir.path(), "es");
    const auto total = silent.durationMs("attendant-female", "paLine");
    ASSERT_TRUE(total.has_value());
    EXPECT_GT(*total, 1500 + QtVoicePlayer::BILINGUAL_GAP_MS);
}

TEST(QtVoicePlayer, WithoutTheBilingualFlagAPaIsNotRepeated) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QDir root(dir.path());
    makePaLanguage(root, "en", false);
    makePaLanguage(root, "es", false);
    makeRecording(dir.filePath("es/attendant-female/vcrew_attendant-female_pa_line.wav"), 22050, 22050 * 2);
    makeRecording(dir.filePath("en/attendant-female/vcrew_attendant-female_pa_line.wav"), 22050, 22050 * 2);
    QtVoicePlayer player(dir.path(), "es");
    EXPECT_TRUE(player.englishFollowUp("attendant-female", "paLine").isEmpty());
    EXPECT_EQ(player.durationMs("attendant-female", "paLine"), 1000);
}
