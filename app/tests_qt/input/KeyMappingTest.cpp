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

TEST(KeyMappingTest, RejectsEmptyOrUnknown) {
    EXPECT_FALSE(parseHotkey("").has_value());
    EXPECT_FALSE(parseHotkey("Ctrl+A, Ctrl+B").has_value());
}

TEST(JoystickValueTest, ParsesDeviceAndButton) {
    const auto ref = parseJoystickValue("Thrustmaster T.16000M/12");
    ASSERT_TRUE(ref.has_value());
    EXPECT_EQ(ref->device, "Thrustmaster T.16000M");
    EXPECT_EQ(ref->button, 12u);
    EXPECT_EQ(joystickValue(ref->device, ref->button), "Thrustmaster T.16000M/12");
    EXPECT_TRUE(parseJoystickValue("0/3").has_value());
    EXPECT_FALSE(parseJoystickValue("stick/0").has_value());
    EXPECT_FALSE(parseJoystickValue("stick").has_value());
}

TEST(JoystickValueTest, ResolvesByNameThenByIndex) {
    const std::vector<JoystickState> states{{0, "Stick A", 0b100}, {1, "Stick B", 0b1}};
    EXPECT_TRUE(JoystickReader::isPressed(*parseJoystickValue("Stick A/3"), states));
    EXPECT_FALSE(JoystickReader::isPressed(*parseJoystickValue("Stick A/1"), states));
    EXPECT_TRUE(JoystickReader::isPressed(*parseJoystickValue("1/1"), states));
    EXPECT_FALSE(JoystickReader::isPressed(*parseJoystickValue("Unknown/1"), states));
}
