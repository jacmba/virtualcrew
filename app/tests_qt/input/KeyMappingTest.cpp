#include <gtest/gtest.h>

#include "infrastructure/input/JoystickReader.h"
#include "infrastructure/input/KeyMapping.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace vc::infra;

TEST(KeyMappingTest, ParsesModifiersAndFunctionKey) {
    const auto hotkey = parseHotkey("Ctrl+Shift+F1");
    ASSERT_TRUE(hotkey.has_value());
    EXPECT_EQ(hotkey->virtualKey, static_cast<unsigned>(VK_F1));
    EXPECT_EQ(hotkey->modifiers, static_cast<unsigned>(MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT));
}

TEST(KeyMappingTest, ParsesLettersAndNavigationKeys) {
    EXPECT_EQ(parseHotkey("Alt+P")->virtualKey, static_cast<unsigned>('P'));
    EXPECT_EQ(parseHotkey("Meta+PgDown")->virtualKey, static_cast<unsigned>(VK_NEXT));
    EXPECT_TRUE(parseHotkey("Meta+PgDown")->modifiers & MOD_WIN);
}

TEST(KeyMappingTest, AModifierKeyOnItsOwnIsAKeyForTheObservedButtons) {
    // push-to-talk keys: Ctrl, Shift, Alt and Caps Lock alone (only observed, never registered)
    for (const auto& [text, key] : {std::pair{"Ctrl", VK_CONTROL}, std::pair{"Shift", VK_SHIFT}, std::pair{"Alt", VK_MENU},
                                    std::pair{"CapsLock", VK_CAPITAL}}) {
        const auto hotkey = parseHotkey(text);
        ASSERT_TRUE(hotkey.has_value()) << text;
        EXPECT_EQ(hotkey->virtualKey, static_cast<unsigned>(key)) << text;
    }
}

TEST(KeyMappingTest, RejectsEmptyOrUnknown) {
    EXPECT_FALSE(parseHotkey("").has_value());
    EXPECT_FALSE(parseHotkey("Ctrl+A, Ctrl+B").has_value());
}

TEST(JoystickValueTest, ParsesDeviceAndButton) {
    const auto ref = parseJoystickValue("Thrustmaster T.16000M/12");
    ASSERT_TRUE(ref.has_value());
    EXPECT_EQ(ref->device, "Thrustmaster T.16000M");
    EXPECT_EQ(ref->button, 12u);
    EXPECT_TRUE(ref->label.empty());
    EXPECT_EQ(joystickValue(ref->device, ref->button), "Thrustmaster T.16000M/12");
    EXPECT_TRUE(parseJoystickValue("0/3").has_value());
    EXPECT_FALSE(parseJoystickValue("stick/0").has_value());
    EXPECT_FALSE(parseJoystickValue("stick/33").has_value());
    EXPECT_FALSE(parseJoystickValue("stick").has_value());
    EXPECT_FALSE(parseJoystickValue("/3").has_value());
}

TEST(JoystickValueTest, ParsesDeviceKeyWithLabel) {
    const auto ref = parseJoystickValue("VID_294B&PID_1900#0/12|Honeycomb Alpha Flight Controls");
    ASSERT_TRUE(ref.has_value());
    EXPECT_EQ(ref->device, "VID_294B&PID_1900#0");
    EXPECT_EQ(ref->button, 12u);
    EXPECT_EQ(ref->label, "Honeycomb Alpha Flight Controls");
    EXPECT_EQ(joystickValue(ref->device, ref->button, ref->label), "VID_294B&PID_1900#0/12|Honeycomb Alpha Flight Controls");
    EXPECT_EQ(joystickDeviceKey(0x294B, 0x1900, 1), "VID_294B&PID_1900#1");
    EXPECT_EQ(joystickDisplayText("VID_294B&PID_1900#0/12|Honeycomb Alpha Flight Controls"),
              "Honeycomb Alpha Flight Controls / 12");
    EXPECT_EQ(joystickDisplayText("Stick A/3"), "Stick A / 3");
}

TEST(JoystickValueTest, ResolvesByNameThenByIndex) {
    const std::vector<JoystickState> states{{0, "Stick A", 0b100}, {1, "Stick B", 0b1}};
    EXPECT_TRUE(JoystickReader::isPressed(*parseJoystickValue("Stick A/3"), states));
    EXPECT_FALSE(JoystickReader::isPressed(*parseJoystickValue("Stick A/1"), states));
    EXPECT_TRUE(JoystickReader::isPressed(*parseJoystickValue("1/1"), states));
    EXPECT_FALSE(JoystickReader::isPressed(*parseJoystickValue("Unknown/1"), states));
}

TEST(JoystickValueTest, ResolvesByVendorProductAndOccurrence) {
    // Every device shares the generic driver name
    const std::string generic = "Microsoft PC-joystick driver";
    const std::vector<JoystickState> states{
        {0, generic, 0b1, "VID_044F&PID_B10A#0", "Thrustmaster"},
        {1, generic, 0b10, "VID_294B&PID_1900#0", "Honeycomb Alpha Flight Controls"},
        {2, generic, 0b100, "VID_294B&PID_1901#0", "Honeycomb Bravo Throttle Quadrant"},
        {3, generic, 0b1000, "VID_294B&PID_1900#1", "Honeycomb Alpha Flight Controls"},
    };
    EXPECT_EQ(JoystickReader::resolve(*parseJoystickValue("VID_294B&PID_1900#0/2"), states)->id, 1u);
    EXPECT_EQ(JoystickReader::resolve(*parseJoystickValue("VID_294B&PID_1900#1/4"), states)->id, 3u);
    EXPECT_EQ(JoystickReader::resolve(*parseJoystickValue("VID_294B&PID_1900/2"), states)->id, 1u);  // no occurrence: #0
    EXPECT_EQ(JoystickReader::resolve(*parseJoystickValue("vid_294b&pid_1901#0/3"), states)->id, 2u);
    EXPECT_TRUE(JoystickReader::isPressed(*parseJoystickValue("VID_294B&PID_1900#0/2"), states));
    EXPECT_FALSE(JoystickReader::isPressed(*parseJoystickValue("VID_294B&PID_1900#0/4"), states));
    EXPECT_TRUE(JoystickReader::isPressed(*parseJoystickValue("VID_294B&PID_1900#1/4"), states));
    // Not connected: no fallback to another device
    EXPECT_EQ(JoystickReader::resolve(*parseJoystickValue("VID_294B&PID_1900#2/1"), states), nullptr);
    EXPECT_EQ(JoystickReader::resolve(*parseJoystickValue("VID_1234&PID_0001#0/1"), states), nullptr);
    EXPECT_FALSE(JoystickReader::isPressed(*parseJoystickValue("VID_1234&PID_0001#0/1"), states));
    // Legacy by name still resolves (first device with that name)
    EXPECT_EQ(JoystickReader::resolve(*parseJoystickValue(generic + "/1"), states)->id, 0u);
}

TEST(KeyMappingTest, TheKeyLeftOfOneOfTheSpanishKeyboardIsSupported) {
    // "º" (masculine ordinal) is Qt::Key_masculine, a Unicode value above the ASCII keys
    const auto hotkey = parseHotkey(QString::fromUtf8("\xC2\xBA"));
    ASSERT_TRUE(hotkey.has_value());
    EXPECT_NE(hotkey->virtualKey, 0u);
    EXPECT_EQ(parseHotkey(QString(QChar(0x00BA)))->virtualKey, hotkey->virtualKey);
    EXPECT_TRUE(parseHotkey(QString::fromUtf8("Ctrl+\xC2\xBA")).has_value());
}

TEST(KeyMappingTest, OemKeysOfOtherLayoutsMapToTheirVirtualKey) {
    // The Spanish layout, loaded without activating it; skipped where it is not installed
    HKL spanish = LoadKeyboardLayoutW(L"0000040A", 0);
    if (spanish == nullptr) {
        GTEST_SKIP() << "Spanish keyboard layout not available";
    }
    EXPECT_EQ(virtualKeyForCharacter(0x00BA, spanish), static_cast<unsigned>(VK_OEM_5));  // º
    EXPECT_EQ(virtualKeyForCharacter(0x00F1, spanish), static_cast<unsigned>(VK_OEM_3));  // ñ
    EXPECT_EQ(virtualKeyForCharacter(U'A', spanish), static_cast<unsigned>('A'));
}

TEST(KeyMappingTest, ACharacterThatTheLayoutDoesNotHaveFallsBackToItsUsualOemKey) {
    // the US layout has no "º": the table gives the key that has it on the Spanish and other layouts
    HKL us = LoadKeyboardLayoutW(L"00000409", 0);
    if (us == nullptr) {
        GTEST_SKIP() << "US keyboard layout not available";
    }
    EXPECT_EQ(virtualKeyForCharacter(0x00BA, us), static_cast<unsigned>(VK_OEM_5));
    EXPECT_EQ(virtualKeyForCharacter(0x0000, us), 0u);
    EXPECT_EQ(virtualKeyForCharacter(0x2603, us), 0u);  // no key at all
}
