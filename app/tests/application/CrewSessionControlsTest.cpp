#include <gtest/gtest.h>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/b38m/B38mModule.h"
#include "application/CrewSession.h"
#include "fakes/Fakes.h"

using namespace vc;
using Kind = app::ButtonBinding::Kind;

namespace {

const app::AircraftIdentity BOEING{"B38M", "BOEING", "Boeing 737 MAX 8"};
const app::AircraftIdentity FENIX{"ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text", "FenixA320 CFM SL"};

const app::ButtonBinding GENERAL_PRIMARY{Kind::Joystick, "VID_294B&PID_190C#0/3|Boeing yoke"};
const app::ButtonBinding GENERAL_SECONDARY{Kind::Keyboard, "Ctrl+F2"};
const app::ButtonBinding FENIX_PRIMARY{Kind::Joystick, "VID_044F&PID_0405#0/3|T.A320 Pilot"};

class CrewSessionControlsTest : public ::testing::Test {
protected:
    CrewSessionControlsTest() {
        settings.stored.cabinCrew = false;
        settings.stored.dispatcher = false;
        settings.stored.primaryButton = GENERAL_PRIMARY;
        settings.stored.secondaryButton = GENERAL_SECONDARY;
        registry.add(std::make_unique<b38m::B38mModule>());
        registry.add(std::make_unique<a32x::A32xModule>());
    }

    void start() {
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
    }
    void tick() {
        clock.now += 100;
        session->tick();
    }

    test::FakeSimulator simulator;
    test::FakeButtonInput buttons;
    test::FakeVoices voices;
    test::MemorySettings settings;
    test::FakeClock clock;
    app::AircraftRegistry registry;
    std::unique_ptr<app::CrewSession> session;
};

}  // namespace

TEST_F(CrewSessionControlsTest, WithoutOverridesTheGeneralBindingsStayWhateverTheAircraft) {
    start();
    simulator.identity = FENIX;
    tick();
    EXPECT_EQ(buttons.primaryBinding, GENERAL_PRIMARY);
    EXPECT_EQ(buttons.secondaryBinding, GENERAL_SECONDARY);
    EXPECT_EQ(buttons.primaryNote, "");
    const int binds = buttons.binds;
    simulator.identity = BOEING;
    tick();
    EXPECT_EQ(buttons.binds, binds);  // nothing to rebind
}

TEST_F(CrewSessionControlsTest, TheOverrideOfTheActiveAircraftIsBoundAndTheOthersFallBack) {
    settings.stored.aircraftControls["a32x"].primary = FENIX_PRIMARY;
    start();
    EXPECT_EQ(buttons.primaryBinding, GENERAL_PRIMARY);

    simulator.identity = FENIX;
    tick();
    EXPECT_EQ(buttons.primaryBinding, FENIX_PRIMARY);
    EXPECT_EQ(buttons.primaryNote, "aircraft override a32x");
    EXPECT_EQ(simulator.primaryBinding, FENIX_PRIMARY);
    // the secondary button has no override: the general one, without a note
    EXPECT_EQ(buttons.secondaryBinding, GENERAL_SECONDARY);
    EXPECT_EQ(buttons.secondaryNote, "");

    simulator.identity = BOEING;
    tick();
    EXPECT_EQ(buttons.primaryBinding, GENERAL_PRIMARY);
    EXPECT_EQ(buttons.primaryNote, "");
}

TEST_F(CrewSessionControlsTest, SavingTheSettingsAppliesTheOverrideOfTheAircraftInFlight) {
    start();
    simulator.identity = FENIX;
    tick();
    EXPECT_EQ(buttons.primaryBinding, GENERAL_PRIMARY);

    app::Settings changed = session->settings();
    changed.aircraftControls["a32x"].primary = FENIX_PRIMARY;
    session->updateSettings(changed);
    tick();
    EXPECT_EQ(buttons.primaryBinding, FENIX_PRIMARY);
    EXPECT_EQ(settings.stored.aircraftControls.at("a32x").primary, FENIX_PRIMARY);

    // the override removed: back to the general one
    changed.aircraftControls.clear();
    session->updateSettings(changed);
    tick();
    EXPECT_EQ(buttons.primaryBinding, GENERAL_PRIMARY);
}

TEST_F(CrewSessionControlsTest, TheSsrPolicyIsNoLongerAnOptionOfTheAircraft) {
    for (const auto& module : registry.modules()) {
        EXPECT_TRUE(module->options().empty()) << module->id();
    }
}
