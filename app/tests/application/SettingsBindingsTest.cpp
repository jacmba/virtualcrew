#include <gtest/gtest.h>

#include "application/Settings.h"

using namespace vc::app;
using Kind = ButtonBinding::Kind;

namespace {

const ButtonBinding STICK{Kind::Joystick, "VID_044F&PID_0405#0/3|T.A320 Pilot"};
const ButtonBinding KEY{Kind::Keyboard, "F9"};

Settings withFenixPrimary() {
    Settings settings;
    settings.aircraftControls["a32x"].primary = STICK;
    return settings;
}

}  // namespace

TEST(EffectiveBindings, WithoutOverridesTheGeneralBindingsApply) {
    Settings settings;
    settings.softMuteButton = KEY;
    const auto effective = effectiveBindings(settings, "a32x");
    EXPECT_EQ(effective.primary, settings.primaryButton);
    EXPECT_EQ(effective.secondary, settings.secondaryButton);
    EXPECT_EQ(effective.softMute, KEY);
    EXPECT_FALSE(effective.primaryOverridden || effective.secondaryOverridden || effective.softMuteOverridden);
}

TEST(EffectiveBindings, AnOverrideReplacesOnlyItsOwnControl) {
    const Settings settings = withFenixPrimary();
    const auto effective = effectiveBindings(settings, "a32x");
    EXPECT_EQ(effective.primary, STICK);
    EXPECT_TRUE(effective.primaryOverridden);
    EXPECT_EQ(effective.secondary, settings.secondaryButton);
    EXPECT_FALSE(effective.secondaryOverridden);
}

TEST(EffectiveBindings, OtherAircraftAndNoAircraftUseTheGeneralBindings) {
    const Settings settings = withFenixPrimary();
    EXPECT_EQ(effectiveBindings(settings, "b38m").primary, settings.primaryButton);
    EXPECT_EQ(effectiveBindings(settings, "").primary, settings.primaryButton);
    EXPECT_FALSE(effectiveBindings(settings, "b38m").primaryOverridden);
}

TEST(EffectiveBindings, AnOverrideOfKindNoneDisablesTheControlForThatAircraft) {
    Settings settings;
    settings.aircraftControls["b38m"].softMute = ButtonBinding{};
    settings.softMuteButton = KEY;
    const auto effective = effectiveBindings(settings, "b38m");
    EXPECT_EQ(effective.softMute.kind, Kind::None);
    EXPECT_TRUE(effective.softMuteOverridden);
    EXPECT_EQ(effectiveBindings(settings, "a32x").softMute, KEY);
}

TEST(EffectiveBindings, EffectiveSettingsKeepEverythingElse) {
    Settings settings = withFenixPrimary();
    settings.volume = 0.3;
    const Settings effective = effectiveSettings(settings, "a32x");
    EXPECT_EQ(effective.primaryButton, STICK);
    EXPECT_EQ(effective.volume, 0.3);
    EXPECT_EQ(effectiveSettings(settings, "b38m"), settings);
}

TEST(EffectiveBindings, AircraftControlsWithoutBindingsAreEmpty) {
    EXPECT_TRUE(AircraftControls{}.empty());
    AircraftControls controls;
    controls.secondary = KEY;
    EXPECT_FALSE(controls.empty());
}
