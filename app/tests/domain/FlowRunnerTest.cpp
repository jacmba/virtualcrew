#include <gtest/gtest.h>

#include "domain/FlowRunner.h"

using namespace vc::domain;

namespace {

Flow flow(std::string id, std::vector<std::string> events) {
    Flow result{std::move(id), "flow", {}};
    for (auto& event : events) {
        result.items.push_back(FlowItem{event, 1000, {}, [event](const VariableReader&) {
                                            return CockpitActions{CockpitAction::keyEvent(event)};
                                        },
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

}  // namespace

TEST(FlowRunner, ItemsAreExecutedAtAHumanPace) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(flow("a", {"ONE", "TWO"}), 0);

    EXPECT_TRUE(runner.update(500, aircraft).actions.empty());
    EXPECT_EQ(names(runner.update(1000, aircraft).actions), (std::vector<std::string>{"ONE"}));
    EXPECT_EQ(names(runner.update(2000, aircraft).actions), (std::vector<std::string>{"TWO"}));
    EXPECT_FALSE(runner.busy());
}

TEST(FlowRunner, QueuedFlowStartsAfterTheCurrentOne) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(flow("a", {"ONE"}), 0);
    runner.start(flow("b", {"TWO"}), 0);

    EXPECT_TRUE(runner.isPendingOrRunning("b"));
    EXPECT_EQ(names(runner.update(5000, aircraft).actions), (std::vector<std::string>{"ONE", "TWO"}));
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

namespace {

/** Item of 1000 ms which holds "HOLD" and executes "END" at its end, after a 1000 ms reach item */
Flow holdFlow(Condition condition = {}) {
    Flow result{"hold", "flow", {}};
    result.items.push_back(verify("reach", 1000));
    FlowItem held{"held", 1000, std::move(condition), [](const VariableReader&) {
                      return CockpitActions{CockpitAction::keyEvent("END")};
                  }, {}};
    held.holdActions = [](const VariableReader&) { return CockpitActions{CockpitAction::keyEvent("HOLD")}; };
    result.items.push_back(std::move(held));
    return result;
}

}  // namespace

TEST(FlowRunner, HoldActionsAreEmittedOnEveryUpdateWhileTheItemIsPerformed) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(holdFlow(), 0);

    EXPECT_TRUE(runner.update(0, aircraft).actions.empty());
    EXPECT_TRUE(runner.update(500, aircraft).actions.empty());
    EXPECT_TRUE(runner.update(999, aircraft).actions.empty());
    // the reach item is finished: the crew member starts holding
    EXPECT_EQ(names(runner.update(1000, aircraft).actions), (std::vector<std::string>{"HOLD"}));
    EXPECT_EQ(names(runner.update(1100, aircraft).actions), (std::vector<std::string>{"HOLD"}));
    EXPECT_EQ(names(runner.update(1900, aircraft).actions), (std::vector<std::string>{"HOLD"}));
    // the item ends: only the end actions, once
    EXPECT_EQ(names(runner.update(2000, aircraft).actions), (std::vector<std::string>{"END"}));
    EXPECT_FALSE(runner.busy());
    EXPECT_TRUE(runner.update(2100, aircraft).actions.empty());
}

TEST(FlowRunner, HoldActionsAreNotEmittedWhenTheConditionIsFalse) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    runner.start(holdFlow([](const VariableReader&) { return false; }), 0);

    EXPECT_TRUE(runner.update(1000, aircraft).actions.empty());
    EXPECT_TRUE(runner.update(1500, aircraft).actions.empty());
    EXPECT_TRUE(runner.update(2000, aircraft).actions.empty());
    EXPECT_FALSE(runner.busy());
}

TEST(FlowRunner, HoldConditionIsEvaluatedOnceWhenTheItemStarts) {
    FlowRunner runner;
    VariableSnapshot aircraft;
    int calls = 0;
    runner.start(holdFlow([&calls](const VariableReader&) { return ++calls == 1; }), 0);

    EXPECT_EQ(names(runner.update(1000, aircraft).actions), (std::vector<std::string>{"HOLD"}));
    EXPECT_EQ(names(runner.update(1500, aircraft).actions), (std::vector<std::string>{"HOLD"}));
    // the end actions evaluate the condition again, as for any item
    runner.update(2000, aircraft);
    EXPECT_EQ(calls, 2);
}
