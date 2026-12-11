// What the first officer does on the MCP of the 737 and on the FCU of the Fenix A320 for each order of the captain.

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

#include "aircraft/a32x/A32xAutoflight.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/b38m/B38mAutoflight.h"
#include "aircraft/b38m/B38mVariables.h"
#include "domain/VariableReader.h"

using namespace vc;
using domain::AutoflightKind;
using domain::AutoflightMode;
using domain::AutoflightOrder;
using domain::CockpitAction;

namespace {

/** The primitives of all the gestures, in order */
std::vector<CockpitAction> primitivesOf(const domain::Gestures& gestures) {
    std::vector<CockpitAction> all;
    for (const auto& gesture : gestures) {
        all.insert(all.end(), gesture.primitives.begin(), gesture.primitives.end());
    }
    return all;
}

/** Sum of the steps written to a variable */
double stepsOf(const domain::Gestures& gestures, std::string_view name) {
    double total = 0.0;
    for (const auto& action : primitivesOf(gestures)) {
        if (action.kind == CockpitAction::Kind::StepVariable && action.name == name) {
            total += action.value;
        }
    }
    return total;
}

int timesWritten(const domain::Gestures& gestures, std::string_view name) {
    int total = 0;
    for (const auto& action : primitivesOf(gestures)) {
        total += action.name == name ? 1 : 0;
    }
    return total;
}

const CockpitAction* findAction(const std::vector<CockpitAction>& actions, std::string_view name, double value) {
    for (const auto& action : actions) {
        if (action.name == name && std::abs(action.value - value) < 1e-9) {
            return &action;
        }
    }
    return nullptr;
}

}  // namespace

// --- Boeing 737 ------------------------------------------------------------------------------------------------------

namespace boeing {

namespace var = vc::b38m::var;

domain::AutoflightPlan plan(const AutoflightOrder& order, const domain::VariableSnapshot& aircraft, bool correction = false) {
    return b38m::planAutoflight(order, aircraft, correction);
}

domain::VariableSnapshot cockpit() {
    domain::VariableSnapshot aircraft;
    aircraft.set(var::SpeedInMach, 0.0);
    aircraft.set(var::SelectedSpeed, 210);
    aircraft.set(var::SelectedAltitude, 3000);
    aircraft.set(var::HeadingBug, 90);
    aircraft.set(var::SelectedVerticalSpeed, 0);
    return aircraft;
}

}  // namespace boeing

TEST(B38mAutoflightPlanTest, AltitudeWritesTheSelectorAndIsDoneWhenAlreadyThere) {
    auto aircraft = boeing::cockpit();
    const auto plan = boeing::plan(AutoflightOrder::altitude(5000, false), aircraft);
    ASSERT_TRUE(plan.accepted);
    const auto actions = primitivesOf(plan.gestures);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].kind, CockpitAction::Kind::InputEvent);
    EXPECT_EQ(actions[0].name, "FCC_ALTITUDE_SEL");
    EXPECT_EQ(actions[0].value, 5000);

    aircraft.set(boeing::var::SelectedAltitude, 5000);
    EXPECT_TRUE(boeing::plan(AutoflightOrder::altitude(5000, false), aircraft).gestures.empty());
}

TEST(B38mAutoflightPlanTest, HeadingSetsTheBugAndTheWrapIsZero) {
    auto aircraft = boeing::cockpit();
    auto actions = primitivesOf(boeing::plan(AutoflightOrder::heading(270), aircraft).gestures);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].name, "HEADING_BUG_SET");
    EXPECT_EQ(actions[0].value, 270);
    actions = primitivesOf(boeing::plan(AutoflightOrder::heading(360), aircraft).gestures);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].value, 0);
}

TEST(B38mAutoflightPlanTest, SpeedInKnotsChangesOverFirstWhenTheDisplayIsInMach) {
    auto aircraft = boeing::cockpit();
    auto actions = primitivesOf(boeing::plan(AutoflightOrder::speed(250), aircraft).gestures);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].name, "FCC_SPEED_SEL");
    EXPECT_EQ(actions[0].value, 250);

    aircraft.set(boeing::var::SpeedInMach, 1);
    actions = primitivesOf(boeing::plan(AutoflightOrder::speed(250), aircraft).gestures);
    ASSERT_GE(actions.size(), 2u);
    EXPECT_EQ(actions.front().name, "FCC_CHANGEOVER");
    EXPECT_EQ(actions.back().name, "FCC_SPEED_SEL");
    EXPECT_EQ(actions.back().value, 250);
    // the correction does not push the changeover a second time
    EXPECT_EQ(timesWritten(boeing::plan(AutoflightOrder::speed(250), aircraft, true).gestures, "B:FCC_CHANGEOVER"), 0);
}

TEST(B38mAutoflightPlanTest, MachIsWrittenTimesOneHundredAfterTheChangeover) {
    auto aircraft = boeing::cockpit();
    auto actions = primitivesOf(boeing::plan(AutoflightOrder::mach(78), aircraft).gestures);
    ASSERT_GE(actions.size(), 2u);
    EXPECT_EQ(actions.front().name, "FCC_CHANGEOVER");
    EXPECT_EQ(actions.back().name, "FCC_SPEED_SEL");
    EXPECT_EQ(actions.back().value, 78);

    aircraft.set(boeing::var::SpeedInMach, 1);
    actions = primitivesOf(boeing::plan(AutoflightOrder::mach(78), aircraft).gestures);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].name, "FCC_SPEED_SEL");
}

TEST(B38mAutoflightPlanTest, MachOutsideTheSelectorIsRejectedWithAReason) {
    const auto plan = boeing::plan(AutoflightOrder::mach(90), boeing::cockpit());
    EXPECT_FALSE(plan.accepted);
    EXPECT_FALSE(plan.reason.empty());
    EXPECT_TRUE(plan.gestures.empty());
}

TEST(B38mAutoflightPlanTest, VerticalSpeedSetsTheValueAndEngagesTheMode) {
    const auto plan = boeing::plan(AutoflightOrder::verticalSpeed(-1000), boeing::cockpit());
    ASSERT_TRUE(plan.accepted);
    const auto actions = primitivesOf(plan.gestures);
    EXPECT_NE(findAction(actions, "FCC_VERTICAL_SPEED_SEL", -1000), nullptr);
    EXPECT_EQ(timesWritten(plan.gestures, "B:FCC_VS") + timesWritten(plan.gestures, "FCC_VS"), 2);  // pushed, released
}

TEST(B38mAutoflightPlanTest, ModesPushTheirButtonAndTheAirbusOnesAreRejected) {
    const auto aircraft = boeing::cockpit();
    for (const auto& [mode, event] : std::vector<std::pair<AutoflightMode, std::string>>{
             {AutoflightMode::Lnav, "FCC_LNAV"},
             {AutoflightMode::Vnav, "FCC_VNAV"},
             {AutoflightMode::LevelChange, "FCC_LVL_CHG"},
             {AutoflightMode::HeadingSelect, "FCC_HDG_SEL"},
             {AutoflightMode::Approach, "FCC_APP"},
             {AutoflightMode::Localizer, "FCC_VOR_LOC"}}) {
        const auto plan = boeing::plan(AutoflightOrder::ofMode(mode), aircraft);
        ASSERT_TRUE(plan.accepted) << event;
        EXPECT_NE(findAction(primitivesOf(plan.gestures), event, 1), nullptr) << event;
        EXPECT_NE(findAction(primitivesOf(plan.gestures), event, 0), nullptr) << event;
    }
    for (const auto mode : {AutoflightMode::ManagedSpeed, AutoflightMode::OpenClimb, AutoflightMode::Expedite,
                            AutoflightMode::Autopilot1On}) {
        const auto plan = boeing::plan(AutoflightOrder::ofMode(mode), aircraft);
        EXPECT_FALSE(plan.accepted);
        EXPECT_FALSE(plan.reason.empty());
    }
}

TEST(B38mAutoflightPlanTest, AutopilotAndAutothrottle) {
    const auto aircraft = boeing::cockpit();
    auto actions = primitivesOf(boeing::plan(AutoflightOrder::ofMode(AutoflightMode::AutopilotOn), aircraft).gestures);
    EXPECT_NE(findAction(actions, "FCC_CMD_1", 1), nullptr);
    actions = primitivesOf(boeing::plan(AutoflightOrder::ofMode(AutoflightMode::AutopilotOff), aircraft).gestures);
    EXPECT_NE(findAction(actions, "FCC_DISENGAGE", 1), nullptr);
    actions = primitivesOf(boeing::plan(AutoflightOrder::ofMode(AutoflightMode::AutothrottleOn), aircraft).gestures);
    EXPECT_NE(findAction(actions, "FCC_AUTOTHROTTLE", 1), nullptr);
}

// --- Fenix A320 ------------------------------------------------------------------------------------------------------

namespace airbus {

namespace var = vc::a32x::var;

domain::AutoflightPlan plan(const AutoflightOrder& order, const domain::VariableSnapshot& aircraft, bool correction = false) {
    return a32x::planAutoflight(order, aircraft, correction);
}

/** Everything managed, the heading and the speed as the windows were left */
domain::VariableSnapshot cockpit() {
    domain::VariableSnapshot aircraft;
    aircraft.set(var::FcuSpeed, 210);
    aircraft.set(var::FcuHeading, 90);
    aircraft.set(var::FcuAltitude, 3000);
    aircraft.set(var::FcuVerticalSpeed, 0);
    aircraft.set(var::SpeedManaged, 0);
    aircraft.set(var::HeadingManaged, 0);
    aircraft.set(var::AltitudeManaged, 0);
    aircraft.set(var::MachMode, 0);
    aircraft.set(var::VerticalSpeedDashed, 1);
    aircraft.set(var::AltitudeScale, 0);
    aircraft.set(var::LampAp1, 0);
    aircraft.set(var::LampAp2, 0);
    aircraft.set(var::LampAthr, 0);
    aircraft.set(var::IndicatedAirspeed, 180);
    aircraft.set(var::Heading, 100);
    aircraft.set(var::Mach, 0.5);
    aircraft.set(var::VerticalSpeed, 0);
    return aircraft;
}

}  // namespace airbus

TEST(A32xAutoflightPlanTest, HeadingTurnsTheShortWayAndPullsTheKnob) {
    auto aircraft = airbus::cockpit();
    auto plan = airbus::plan(AutoflightOrder::heading(270), aircraft);
    ASSERT_TRUE(plan.accepted);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderHeading), 180);  // 90 -> 270: half a turn, to the right
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::KnobHeading), 1);

    // 350 from 10: 20 to the left, through north
    aircraft.set(airbus::var::FcuHeading, 10);
    plan = airbus::plan(AutoflightOrder::heading(350), aircraft);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderHeading), -20);
    // 10 from 350: 20 to the right
    aircraft.set(airbus::var::FcuHeading, 350);
    plan = airbus::plan(AutoflightOrder::heading(10), aircraft);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderHeading), 20);
    // 360 is north
    aircraft.set(airbus::var::FcuHeading, 355);
    plan = airbus::plan(AutoflightOrder::heading(360), aircraft);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderHeading), 5);
}

TEST(A32xAutoflightPlanTest, ABigTurnIsWrittenInChunksOfAtMostTenCountsInOneGesture) {
    const auto plan = airbus::plan(AutoflightOrder::heading(180), airbus::cockpit());
    ASSERT_EQ(plan.gestures.size(), 1u);
    for (const auto& action : plan.gestures[0].primitives) {
        if (action.name == airbus::var::EncoderHeading) {
            EXPECT_LE(std::abs(action.value), a32x::ENCODER_CHUNK);
        }
    }
}

TEST(A32xAutoflightPlanTest, AManagedHeadingStartsFromTheCompass) {
    auto aircraft = airbus::cockpit();
    aircraft.set(airbus::var::HeadingManaged, 1);
    aircraft.set(airbus::var::FcuHeading, 0);
    const auto plan = airbus::plan(AutoflightOrder::heading(110), aircraft);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderHeading), 10);  // the compass says 100
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::KnobHeading), 1);
}

TEST(A32xAutoflightPlanTest, TheCorrectionDoesNotPullAgainAndDoesNothingWhenRight) {
    auto aircraft = airbus::cockpit();
    aircraft.set(airbus::var::FcuHeading, 268);
    auto plan = airbus::plan(AutoflightOrder::heading(270), aircraft, true);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderHeading), 2);
    EXPECT_EQ(timesWritten(plan.gestures, airbus::var::KnobHeading), 0);
    aircraft.set(airbus::var::FcuHeading, 270);
    EXPECT_TRUE(airbus::plan(AutoflightOrder::heading(270), aircraft, true).gestures.empty());
}

TEST(A32xAutoflightPlanTest, SpeedDialsFromTheWindowAndPullsTheKnob) {
    auto plan = airbus::plan(AutoflightOrder::speed(250), airbus::cockpit());
    ASSERT_TRUE(plan.accepted);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderSpeed), 40);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::KnobSpeed), 1);
    EXPECT_EQ(timesWritten(plan.gestures, airbus::var::SpeedMach), 0);
}

TEST(A32xAutoflightPlanTest, ManagedSpeedStartsFromTheSpeedFlown) {
    auto aircraft = airbus::cockpit();
    aircraft.set(airbus::var::SpeedManaged, 1);
    const auto plan = airbus::plan(AutoflightOrder::speed(250), aircraft);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderSpeed), 70);  // 180 kt flown
}

TEST(A32xAutoflightPlanTest, MachSwitchesTheWindowAndDialsHundredthsFromTheMachFlown) {
    const auto plan = airbus::plan(AutoflightOrder::mach(78), airbus::cockpit());
    ASSERT_TRUE(plan.accepted);
    const auto actions = primitivesOf(plan.gestures);
    ASSERT_FALSE(actions.empty());
    EXPECT_EQ(actions.front().name, airbus::var::SpeedMach);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderSpeed), 28);  // from .50
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::KnobSpeed), 1);

    auto aircraft = airbus::cockpit();
    aircraft.set(airbus::var::MachMode, 1);
    aircraft.set(airbus::var::FcuSpeed, 0.74);
    const auto already = airbus::plan(AutoflightOrder::mach(78), aircraft);
    EXPECT_EQ(timesWritten(already.gestures, airbus::var::SpeedMach), 0);
    EXPECT_EQ(stepsOf(already.gestures, airbus::var::EncoderSpeed), 4);
}

TEST(A32xAutoflightPlanTest, AltitudeUsesTheThousandsScaleForBigChangesAndRestoresTheSwitch) {
    auto aircraft = airbus::cockpit();
    aircraft.set(airbus::var::FcuAltitude, 3000);
    auto plan = airbus::plan(AutoflightOrder::altitude(12500, false), aircraft);
    ASSERT_TRUE(plan.accepted);
    // 9 thousands at the 1000 scale, 5 hundreds at the 100 scale
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderAltitude), 9 + 5);
    const auto actions = primitivesOf(plan.gestures);
    EXPECT_NE(findAction(actions, airbus::var::AltitudeScale, 1), nullptr);
    // back at the 100 scale (where it was) after the hundreds
    const CockpitAction* lastScale = nullptr;
    for (const auto& action : actions) {
        lastScale = action.name == airbus::var::AltitudeScale ? &action : lastScale;
    }
    ASSERT_NE(lastScale, nullptr);
    EXPECT_EQ(lastScale->value, 0);

    plan = airbus::plan(AutoflightOrder::altitude(2000, false), aircraft);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderAltitude), -1);  // one thousand down

    aircraft.set(airbus::var::FcuAltitude, 5000);
    EXPECT_TRUE(airbus::plan(AutoflightOrder::altitude(5000, false), aircraft).gestures.empty());
}

TEST(A32xAutoflightPlanTest, VerticalSpeedDialsFromZeroWhenDashedAndPullsTheKnob) {
    const auto plan = airbus::plan(AutoflightOrder::verticalSpeed(-1500), airbus::cockpit());
    ASSERT_TRUE(plan.accepted);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::EncoderVerticalSpeed), -15);
    EXPECT_EQ(stepsOf(plan.gestures, airbus::var::KnobVerticalSpeed), 1);
}

TEST(A32xAutoflightPlanTest, ModesPushPullAndPressAndTheBoeingOnesAreRejected) {
    auto aircraft = airbus::cockpit();
    const auto steps = [&](AutoflightMode mode, std::string_view name) {
        return stepsOf(airbus::plan(AutoflightOrder::ofMode(mode), aircraft).gestures, name);
    };
    EXPECT_EQ(steps(AutoflightMode::ManagedSpeed, airbus::var::KnobSpeed), -1);
    EXPECT_EQ(steps(AutoflightMode::SelectedSpeed, airbus::var::KnobSpeed), 1);
    EXPECT_EQ(steps(AutoflightMode::ManagedHeading, airbus::var::KnobHeading), -1);
    EXPECT_EQ(steps(AutoflightMode::SelectedHeading, airbus::var::KnobHeading), 1);
    EXPECT_EQ(steps(AutoflightMode::OpenClimb, airbus::var::KnobAltitude), 1);
    EXPECT_EQ(steps(AutoflightMode::OpenDescent, airbus::var::KnobAltitude), 1);
    EXPECT_EQ(steps(AutoflightMode::Approach, airbus::var::Appr), 1);
    EXPECT_EQ(steps(AutoflightMode::Localizer, airbus::var::Loc), 1);
    EXPECT_EQ(steps(AutoflightMode::Expedite, airbus::var::Exped), 1);
    EXPECT_EQ(steps(AutoflightMode::AutopilotOn, airbus::var::Ap1), 1);
    for (const auto mode : {AutoflightMode::Lnav, AutoflightMode::Vnav, AutoflightMode::LevelChange}) {
        const auto plan = airbus::plan(AutoflightOrder::ofMode(mode), aircraft);
        EXPECT_FALSE(plan.accepted);
        EXPECT_FALSE(plan.reason.empty());
    }
}

TEST(A32xAutoflightPlanTest, AButtonThatIsAlreadyAsOrderedIsNotPressed) {
    auto aircraft = airbus::cockpit();
    aircraft.set(airbus::var::LampAp1, 1);
    EXPECT_TRUE(airbus::plan(AutoflightOrder::ofMode(AutoflightMode::AutopilotOn), aircraft).gestures.empty());
    EXPECT_EQ(stepsOf(airbus::plan(AutoflightOrder::ofMode(AutoflightMode::AutopilotOff), aircraft).gestures,
                      airbus::var::Ap1),
              1);
    EXPECT_TRUE(airbus::plan(AutoflightOrder::ofMode(AutoflightMode::AutothrottleOff), aircraft).gestures.empty());
}

TEST(A32xAutoflightPlanTest, OutOfRangeValuesAreRejected) {
    for (const auto& order : {AutoflightOrder::heading(400), AutoflightOrder::altitude(60000, false),
                              AutoflightOrder::speed(50), AutoflightOrder::mach(120),
                              AutoflightOrder::verticalSpeed(7000)}) {
        const auto plan = airbus::plan(order, airbus::cockpit());
        EXPECT_FALSE(plan.accepted);
        EXPECT_FALSE(plan.reason.empty());
    }
}
