#include <gtest/gtest.h>

#include "domain/FlowRunner.h"

using namespace vc::domain;

namespace {

CockpitAction key(const std::string& name) {
    return CockpitAction::keyEvent(name);
}

/** Items of 1000 ms, each with one gesture */
Flow flow(std::string id, std::vector<std::string> events) {
    Flow result{std::move(id), "flow", {}};
    for (auto& event : events) {
        result.items.push_back(FlowItem{event,
                                        1000,
                                        {},
                                        [event](const VariableReader&) { return oneGesture({key(event)}); },
                                        {},
                                        {},
                                        {}});
    }
    return result;
}

std::vector<std::string> names(const CockpitActions& actions) {
    std::vector<std::string> result;
    for (const auto& action : actions) {
        result.push_back(action.name);
    }
    return result;
}

using Names = std::vector<std::string>;

/** The runner updated every 100 ms up to `until`: when each action was emitted */
std::vector<std::pair<TimeMs, std::string>> timeline(FlowRunner& runner, const VariableReader& aircraft, TimeMs until,
                                                     const std::function<bool(TimeMs)>& speaking = {}) {
    std::vector<std::pair<TimeMs, std::string>> result;
    for (TimeMs now = 0; now <= until; now += 100) {
        for (const auto& action : runner.update(now, aircraft, speaking && speaking(now)).actions) {
            result.emplace_back(now, action.name);
        }
    }
    return result;
}

}  // namespace

TEST(FlowRunner, ReactionDelayIsBetweenOneAndAHalfAndThreeSecondsAndDeterministic) {
    for (const std::string id : {"a", "beforeStart", "lineUp", "secure", "afterLanding"}) {
        const int delay = FlowRunner::reactionDelayMs(id);
        EXPECT_GE(delay, 1500);
        EXPECT_LE(delay, 3000);
        EXPECT_EQ(delay, FlowRunner::reactionDelayMs(id));
    }
}

TEST(FlowRunner, TheFirstItemStartsAfterTheReactionDelayAndItsActionsAtItsStart) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(flow("a", {"ONE", "TWO"}), 0);
    const TimeMs reaction = FlowRunner::reactionDelayMs("a");

    EXPECT_TRUE(runner.update(reaction - 100, aircraft).actions.empty());
    EXPECT_EQ(names(runner.update(reaction, aircraft).actions), (Names{"ONE"}));
    // the rest of the item is the pause before the next one
    EXPECT_TRUE(runner.update(reaction + 900, aircraft).actions.empty());
    EXPECT_EQ(names(runner.update(reaction + 1000, aircraft).actions), (Names{"TWO"}));
    EXPECT_TRUE(runner.busy());
    EXPECT_TRUE(runner.update(reaction + 2000, aircraft).actions.empty());
    EXPECT_FALSE(runner.busy());
}

TEST(FlowRunner, QueuedFlowStartsAfterTheCurrentOneAndItsReactionDelay) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(flow("a", {"ONE"}), 0);
    runner.start(flow("b", {"TWO"}), 0);

    EXPECT_TRUE(runner.isPendingOrRunning("b"));
    const TimeMs second = FlowRunner::reactionDelayMs("a") + 1000 + FlowRunner::reactionDelayMs("b");
    EXPECT_EQ(names(runner.update(second - 100, aircraft).actions), (Names{"ONE"}));
    EXPECT_EQ(names(runner.update(second, aircraft).actions), (Names{"TWO"}));
    EXPECT_TRUE(runner.isPendingOrRunning("b"));
    runner.update(second + 1000, aircraft);
    EXPECT_FALSE(runner.isPendingOrRunning("b"));
}

TEST(FlowRunner, ItemWhoseConditionIsFalseIsSkipped) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    auto f = flow("a", {"ONE"});
    f.items[0].condition = [](const VariableReader&) { return false; };
    runner.start(f, 0);

    EXPECT_TRUE(runner.update(5000, aircraft).actions.empty());
    EXPECT_FALSE(runner.busy());
}

TEST(FlowRunner, GesturesOfAnItemAreSeparatedByAHumanPause) {
    VariableSnapshot aircraft;
    Flow f{"a", "flow", {}};
    f.items.push_back(FlowItem{"lights", 500, {},
                               [](const VariableReader&) {
                                   return Gestures{Gesture{{key("LEFT")}, std::nullopt},
                                                   Gesture{{key("RIGHT")}, std::nullopt},
                                                   Gesture{{key("THIRD")}, std::nullopt}};
                               },
                               {}, {}, {}});
    f.items.push_back(FlowItem{"next", 500, {}, [](const VariableReader&) { return oneGesture({key("NEXT")}); }, {}, {}, {}});
    FlowRunner runner;
    runner.start(f, 0);

    const auto actions = timeline(runner, aircraft, 15000);
    ASSERT_EQ(actions.size(), 4u);
    EXPECT_EQ(actions[0].second, "LEFT");
    EXPECT_EQ(actions[1].second, "RIGHT");
    EXPECT_EQ(actions[2].second, "THIRD");
    EXPECT_EQ(actions[3].second, "NEXT");
    EXPECT_EQ(actions[0].first, FlowRunner::reactionDelayMs("a"));
    // 400 to 700 ms between the gestures, also between the last one and the first one of the next item
    for (std::size_t i = 1; i < actions.size(); ++i) {
        EXPECT_GE(actions[i].first - actions[i - 1].first, 400) << i;
        EXPECT_LE(actions[i].first - actions[i - 1].first, 800) << i;
    }
}

TEST(FlowRunner, PrimitivesOfAGestureAreGestureStepApartAndMarkedAsContinuing) {
    VariableSnapshot aircraft;
    Flow f{"a", "flow", {}};
    f.items.push_back(FlowItem{"guard", 500, {},
                               [](const VariableReader&) {
                                   return oneGesture({key("COVER_OPEN"), key("SWITCH"), key("COVER_CLOSE")});
                               },
                               {}, {}, {}});
    FlowRunner runner;
    runner.start(f, 0);
    const TimeMs start = FlowRunner::reactionDelayMs("a");

    EXPECT_TRUE(runner.update(start - 1, aircraft).actions.empty());
    auto first = runner.update(start, aircraft).actions;
    ASSERT_EQ(first.size(), 1u);
    EXPECT_EQ(first[0].name, "COVER_OPEN");
    EXPECT_FALSE(first[0].continuesGesture);
    EXPECT_TRUE(runner.update(start + GESTURE_STEP_MS - 1, aircraft).actions.empty());
    auto second = runner.update(start + GESTURE_STEP_MS, aircraft).actions;
    ASSERT_EQ(second.size(), 1u);
    EXPECT_EQ(second[0].name, "SWITCH");
    EXPECT_TRUE(second[0].continuesGesture);
    EXPECT_EQ(names(runner.update(start + 2 * GESTURE_STEP_MS, aircraft).actions), (Names{"COVER_CLOSE"}));
}

TEST(FlowRunner, ItemLastsAtLeastAsLongAsItsGestures) {
    VariableSnapshot aircraft;
    Flow f{"a", "flow", {}};
    // 100 ms item with three gestures: the next item cannot start before they are over
    f.items.push_back(FlowItem{"many", 100, {},
                               [](const VariableReader&) {
                                   return Gestures{Gesture{{key("A")}, 600}, Gesture{{key("B")}, 600}, Gesture{{key("C")}, 600}};
                               },
                               {}, {}, {}});
    f.items.push_back(FlowItem{"next", 100, {}, [](const VariableReader&) { return oneGesture({key("NEXT")}); }, {}, {}, {}});
    FlowRunner runner;
    runner.start(f, 0);

    const auto actions = timeline(runner, aircraft, 10000);
    ASSERT_EQ(actions.size(), 4u);
    EXPECT_EQ(actions[3].second, "NEXT");
    EXPECT_GE(actions[3].first - actions[2].first, 400);
}

TEST(FlowRunner, NothingStartsWhileSomebodySpeaks) {
    VariableSnapshot aircraft;
    FlowRunner runner;
    runner.start(flow("a", {"ONE", "TWO"}), 0);
    const TimeMs reaction = FlowRunner::reactionDelayMs("a");
    const TimeMs speechEnd = reaction + 4000;

    const auto actions = timeline(runner, aircraft, 15000, [speechEnd](TimeMs now) { return now < speechEnd; });
    ASSERT_EQ(actions.size(), 2u);
    // the first item waited for the end of the speech and a human pause, the second one follows its duration
    EXPECT_GE(actions[0].first, speechEnd + 400);
    EXPECT_LE(actions[0].first, speechEnd + 800);
    EXPECT_GE(actions[1].first - actions[0].first, 1000);
}

TEST(FlowRunner, TheNextItemWaitsForTheSpeechOfTheCurrentOne) {
    VariableSnapshot aircraft;
    Flow f{"a", "flow", {}};
    f.items.push_back(FlowItem{"announce", 500, {}, {}, {Utterance::pm("hello")}, {}, {}});
    f.items.push_back(FlowItem{"next", 500, {}, [](const VariableReader&) { return oneGesture({key("NEXT")}); }, {}, {}, {}});
    FlowRunner runner;
    runner.start(f, 0);
    const TimeMs reaction = FlowRunner::reactionDelayMs("a");

    // the announcement is queued by the caller at once: the speech goes on for 3 s
    const auto first = runner.update(reaction, aircraft, false);
    ASSERT_EQ(first.speech.size(), 1u);
    EXPECT_TRUE(runner.update(reaction + 600, aircraft, true).actions.empty());
    EXPECT_TRUE(runner.update(reaction + 3000, aircraft, true).actions.empty());
    // the speech is over: a human pause before the next item
    EXPECT_TRUE(runner.update(reaction + 3100, aircraft, false).actions.empty());
    EXPECT_EQ(names(runner.update(reaction + 3900, aircraft, false).actions), (Names{"NEXT"}));
}

namespace {

/** Item of 1000 ms which holds "HOLD" and executes "END" at its end, after a 1000 ms reach item */
Flow holdFlow(Condition condition = {}) {
    Flow result{"hold", "flow", {}};
    result.items.push_back(verify("reach", 1000));
    FlowItem held{"held", 1000, std::move(condition), {}, {}, {}, {}};
    held.holdActions = [](const VariableReader&) { return CockpitActions{key("HOLD")}; };
    held.release = [](const VariableReader&) { return CockpitActions{key("END")}; };
    result.items.push_back(std::move(held));
    return result;
}

}  // namespace

TEST(FlowRunner, HoldActionsAreEmittedOnEveryUpdateWhileTheItemIsPerformed) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(holdFlow(), 0);
    const TimeMs held = FlowRunner::reactionDelayMs("hold") + 1000;

    EXPECT_TRUE(runner.update(0, aircraft).actions.empty());
    EXPECT_TRUE(runner.update(held - 1, aircraft).actions.empty());
    // the reach item is finished: the crew member starts holding
    EXPECT_EQ(names(runner.update(held, aircraft).actions), (Names{"HOLD"}));
    EXPECT_EQ(names(runner.update(held + 100, aircraft).actions), (Names{"HOLD"}));
    EXPECT_EQ(names(runner.update(held + 900, aircraft).actions), (Names{"HOLD"}));
    // the item ends: only the release, once
    EXPECT_EQ(names(runner.update(held + 1000, aircraft).actions), (Names{"END"}));
    EXPECT_FALSE(runner.busy());
    EXPECT_TRUE(runner.update(held + 1100, aircraft).actions.empty());
}

TEST(FlowRunner, HoldActionsAreNotEmittedWhenTheConditionIsFalse) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(holdFlow([](const VariableReader&) { return false; }), 0);

    EXPECT_TRUE(runner.update(4000, aircraft).actions.empty());
    EXPECT_TRUE(runner.update(4500, aircraft).actions.empty());
    EXPECT_TRUE(runner.update(8000, aircraft).actions.empty());
    EXPECT_FALSE(runner.busy());
}

TEST(FlowRunner, HoldConditionIsEvaluatedWhenTheItemStartsAndAgainForTheRelease) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    int calls = 0;
    runner.start(holdFlow([&calls](const VariableReader&) { return ++calls == 1; }), 0);
    const TimeMs held = FlowRunner::reactionDelayMs("hold") + 1000;

    EXPECT_EQ(names(runner.update(held, aircraft).actions), (Names{"HOLD"}));
    EXPECT_EQ(names(runner.update(held + 500, aircraft).actions), (Names{"HOLD"}));
    // the release evaluates the condition again
    runner.update(held + 1000, aircraft);
    EXPECT_EQ(calls, 2);
}
