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
