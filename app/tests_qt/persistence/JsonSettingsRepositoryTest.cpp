#include <gtest/gtest.h>

#include <QFile>
#include <QTemporaryDir>

#include "infrastructure/persistence/JsonSettingsRepository.h"

using vc::app::ButtonBinding;
using vc::app::Settings;
using vc::infra::JsonSettingsRepository;

namespace {
void writeFile(const QString& path, const QByteArray& content) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(content);
}
}  // namespace

TEST(JsonSettingsRepository, MissingFileGivesDefaults) {
    QTemporaryDir dir;
    JsonSettingsRepository repo(dir.filePath("none/settings.json"));
    EXPECT_EQ(repo.load(), Settings{});
}

TEST(JsonSettingsRepository, RoundTrip) {
    QTemporaryDir dir;
    JsonSettingsRepository repo(dir.filePath("sub/settings.json"));  // folder is created

    Settings s;
    s.userSeat = vc::domain::Seat::FirstOfficer;
    s.captainVoice = "female";
    s.firstOfficerVoice = "male";
    s.volume = 0.35;
    s.primaryButton = {ButtonBinding::Kind::Keyboard, "Ctrl+Shift+F1"};
    s.secondaryButton = {ButtonBinding::Kind::Joystick, "dev/3"};
    s.aircraftOptions["B38M"]["ssr"] = "always";
    s.aircraftOptions["B38M"]["flaps"] = "one";
    s.aircraftOptions["A20N"]["x"] = "y";
    repo.save(s);

    EXPECT_EQ(JsonSettingsRepository(dir.filePath("sub/settings.json")).load(), s);
}

TEST(JsonSettingsRepository, TolerantLoad) {
    QTemporaryDir dir;
    const QString path = dir.filePath("settings.json");
    writeFile(path, R"({"userSeat":"bogus","captainVoice":5,"firstOfficerVoice":"male","volume":"loud",
        "primaryButton":{"kind":"nope","value":"x"},"secondaryButton":{"kind":"keyboard","value":"F2"},
        "aircraftOptions":{"B38M":{"a":"b","c":1},"bad":3}})");

    const Settings s = JsonSettingsRepository(path).load();
    const Settings defaults;
    EXPECT_EQ(s.userSeat, defaults.userSeat);
    EXPECT_EQ(s.captainVoice, defaults.captainVoice);
    EXPECT_EQ(s.firstOfficerVoice, "male");
    EXPECT_EQ(s.volume, defaults.volume);
    EXPECT_EQ(s.primaryButton.kind, defaults.primaryButton.kind);
    EXPECT_EQ(s.primaryButton.value, "x");
    EXPECT_EQ(s.secondaryButton, (ButtonBinding{ButtonBinding::Kind::Keyboard, "F2"}));
    ASSERT_EQ(s.aircraftOptions.count("B38M"), 1u);
    EXPECT_EQ(s.aircraftOptions.at("B38M").size(), 1u);
}

TEST(JsonSettingsRepository, CorruptFileGivesDefaults) {
    QTemporaryDir dir;
    const QString path = dir.filePath("settings.json");
    writeFile(path, "{ not json");
    EXPECT_EQ(JsonSettingsRepository(path).load(), Settings{});
}
