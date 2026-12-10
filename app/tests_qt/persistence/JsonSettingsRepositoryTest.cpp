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
    s.voiceLanguage = "de";
    s.cabinCrew = false;
    s.dispatcher = false;
    s.cabinVolume = 0.25;
    s.attendantVoice = "male";
    s.primaryButton = {ButtonBinding::Kind::Keyboard, "Ctrl+Shift+F1"};
    s.secondaryButton = {ButtonBinding::Kind::Joystick, "dev/3"};
    s.operationMode = vc::app::OperationMode::VoiceRecognition;
    s.softMuteButton = {ButtonBinding::Kind::Keyboard, "Ctrl"};
    s.audioInputDevice = "Headset (USB)";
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

TEST(JsonSettingsRepository, VoiceRecognitionDefaultsKeepTheButtonMode) {
    const Settings defaults;
    EXPECT_EQ(defaults.operationMode, vc::app::OperationMode::Button);
    EXPECT_EQ(defaults.softMuteButton.kind, ButtonBinding::Kind::None);
    EXPECT_TRUE(defaults.audioInputDevice.empty());

    QTemporaryDir dir;
    const QString path = dir.filePath("settings.json");
    writeFile(path, R"({"volume":0.5})");  // settings written by a version without the voice recognition
    const Settings old = JsonSettingsRepository(path).load();
    EXPECT_EQ(old.operationMode, vc::app::OperationMode::Button);
    EXPECT_EQ(old.softMuteButton, defaults.softMuteButton);
    writeFile(path, R"({"operationMode":"voice","softMuteButton":{"kind":"joystick","value":"dev/4"},"audioInputDevice":"Mic"})");
    const Settings voice = JsonSettingsRepository(path).load();
    EXPECT_EQ(voice.operationMode, vc::app::OperationMode::VoiceRecognition);
    EXPECT_EQ(voice.softMuteButton, (ButtonBinding{ButtonBinding::Kind::Joystick, "dev/4"}));
    EXPECT_EQ(voice.audioInputDevice, "Mic");
    writeFile(path, R"({"operationMode":"telepathy"})");
    EXPECT_EQ(JsonSettingsRepository(path).load().operationMode, vc::app::OperationMode::Button);
}

TEST(JsonSettingsRepository, VoiceLanguageDefaultsToEnglish) {
    EXPECT_EQ(Settings{}.voiceLanguage, "en");

    QTemporaryDir dir;
    const QString path = dir.filePath("settings.json");
    writeFile(path, R"({"volume":0.5})");  // settings written by a version without the voice language
    EXPECT_EQ(JsonSettingsRepository(path).load().voiceLanguage, "en");
    writeFile(path, R"({"voiceLanguage":7})");
    EXPECT_EQ(JsonSettingsRepository(path).load().voiceLanguage, "en");
    writeFile(path, R"({"voiceLanguage":""})");
    EXPECT_EQ(JsonSettingsRepository(path).load().voiceLanguage, "en");
    writeFile(path, R"({"voiceLanguage":"es"})");
    EXPECT_EQ(JsonSettingsRepository(path).load().voiceLanguage, "es");
}

TEST(JsonSettingsRepository, CorruptFileGivesDefaults) {
    QTemporaryDir dir;
    const QString path = dir.filePath("settings.json");
    writeFile(path, "{ not json");
    EXPECT_EQ(JsonSettingsRepository(path).load(), Settings{});
}

TEST(JsonSettingsRepository, CabinCrewSettingsDefaultAndAreTolerant) {
    QTemporaryDir dir;
    const QString path = dir.filePath("settings.json");
    writeFile(path, R"({"volume":0.5})");  // settings written by a version without the cabin crew
    Settings s = JsonSettingsRepository(path).load();
    EXPECT_TRUE(s.cabinCrew);
    EXPECT_DOUBLE_EQ(s.cabinVolume, 0.6);
    EXPECT_EQ(s.attendantVoice, "female");
    EXPECT_EQ(s.attendantVoiceName(), "attendant-female");

    writeFile(path, R"({"cabinCrew":"yes","cabinVolume":7,"attendantVoice":"robot"})");
    s = JsonSettingsRepository(path).load();
    EXPECT_TRUE(s.cabinCrew);
    EXPECT_DOUBLE_EQ(s.cabinVolume, 1.0);
    EXPECT_EQ(s.attendantVoice, "female");
}

TEST(JsonSettingsRepository, DispatcherSettingDefaultsToOnIndependentOfTheCabinCrew) {
    QTemporaryDir dir;
    const QString path = dir.filePath("settings.json");
    writeFile(path, R"({"cabinCrew":false})");  // settings written by a version without the dispatcher
    Settings s = JsonSettingsRepository(path).load();
    EXPECT_FALSE(s.cabinCrew);
    EXPECT_TRUE(s.dispatcher);
    EXPECT_EQ(Settings::dispatcherVoiceName(), "dispatcher");

    writeFile(path, R"({"dispatcher":false})");
    EXPECT_FALSE(JsonSettingsRepository(path).load().dispatcher);
    writeFile(path, R"({"dispatcher":"no"})");  // not a boolean: the default
    EXPECT_TRUE(JsonSettingsRepository(path).load().dispatcher);
}
