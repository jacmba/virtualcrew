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

}  // namespace

TEST(QtVoicePlayer, SnakeCaseConvertsPhraseIds) {
    EXPECT_EQ(QtVoicePlayer::snakeCase("positiveRate"), "positive_rate");
    EXPECT_EQ(QtVoicePlayer::snakeCase("v1"), "v_1");
    EXPECT_EQ(QtVoicePlayer::snakeCase("flapsOne"), "flaps_one");
    EXPECT_EQ(QtVoicePlayer::snakeCase("rotate"), "rotate");
}

TEST(QtVoicePlayer, BuildsFilePath) {
    QtVoicePlayer player("C:/voices");
    EXPECT_EQ(player.filePath("male", "positiveRate"), "C:/voices/male/vcrew_male_positive_rate.wav");
}

TEST(QtVoicePlayer, ParsesWavDurationAndReportsMissing) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    ASSERT_TRUE(QDir(dir.path()).mkpath("male"));
    QFile file(dir.filePath("male/vcrew_male_positive_rate.wav"));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(makeWav(22050, 22050 * 2 * 3 / 2));  // 1.5 s
    file.close();

    QtVoicePlayer player(dir.path());
    EXPECT_EQ(player.durationMs("male", "positiveRate"), 1500);
    EXPECT_EQ(player.durationMs("male", "positiveRate"), 1500);  // cached
    EXPECT_TRUE(player.hasRecording("male", "positiveRate"));
    EXPECT_FALSE(player.hasRecording("male", "rotate"));
    EXPECT_FALSE(player.durationMs("male", "rotate").has_value());
    EXPECT_EQ(player.availableVoices(), QStringList{"male"});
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
    QtVoicePlayer player("D:/projects/virtual-crew-voices");
    if (!player.hasRecording("male", "v1")) {
        GTEST_SKIP() << "voice pack not available";
    }
    const auto duration = player.durationMs("male", "v1");
    ASSERT_TRUE(duration.has_value());
    EXPECT_GT(*duration, 200);
    EXPECT_LT(*duration, 5000);
}
