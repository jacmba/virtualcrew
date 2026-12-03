#include <gtest/gtest.h>

#include "domain/ProcedureRunner.h"
#include "fakes/Fakes.h"

using namespace vc::domain;
using vc::test::phrases;

namespace {

Procedure sampleProcedure() {
    Procedure procedure;
    procedure.id = "sample";
    procedure.steps.emplace_back(OrderStep{
        "go", {}, {}, "go", [](const VariableReader&) { return std::optional<PhraseId>("going"); }, std::nullopt,
        [](const VariableReader&) { return oneGesture({CockpitAction::keyEvent("GO")}); }});
    procedure.steps.emplace_back(
        CalloutStep{"fast", [](const VariableReader& a) { return a.read("SPEED") >= 80; }, {}, "fast"});
    procedure.steps.emplace_back(OrderStep{"up",
                                           [](const VariableReader& a) { return a.read("SPEED") >= 100; },
                                           [](const VariableReader& a) { return a.isOn("UP"); },
                                           "up",
                                           {},
                                           PhraseId("tooSlow"),
                                           {}});
    procedure.abort = Procedure::Abort{
        [](const VariableReader& a, std::size_t) { return a.read("SPEED") < 90; }, "stop", {}};
    procedure.reset = [](const VariableReader& a) { return a.isOn("RESET"); };
    return procedure;
}

}  // namespace

TEST(ProcedureRunner, OrderIsGivenByThePilotFlyingAndConfirmedWithTheActions) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 0);

    EXPECT_EQ(runner.nextOrderId(), "go");
    const auto output = runner.input(CrewInput::Primary, aircraft);

    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PF:go", "PM:going"}));
    ASSERT_EQ(output.speech[1].actions.size(), 1u);
    EXPECT_EQ(output.speech[1].actions[0].primitives[0].name, "GO");
    EXPECT_EQ(runner.currentStepId(), "fast");
}

TEST(ProcedureRunner, CalloutIsMadeWhenItsConditionIsMet) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 0);
    runner.input(CrewInput::Primary, aircraft);

    EXPECT_TRUE(runner.update(aircraft).speech.empty());
    aircraft.set("SPEED", 85);
    EXPECT_EQ(phrases(runner.update(aircraft).speech), (std::vector<std::string>{"PM:fast"}));
    EXPECT_EQ(runner.currentStepId(), "up");
}

TEST(ProcedureRunner, UnavailableOrderGetsTheAnswerOfThePilotMonitoring) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 0);
    runner.input(CrewInput::Primary, aircraft);
    aircraft.set("SPEED", 85);
    runner.update(aircraft);

    const auto output = runner.input(CrewInput::Primary, aircraft);
    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PF:up", "PM:tooSlow"}));
    EXPECT_EQ(runner.currentStepId(), "up");
}

TEST(ProcedureRunner, OrderDoneManuallyIsSkippedAndTheProcedureCompletes) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 0);
    runner.input(CrewInput::Primary, aircraft);
    aircraft.set("SPEED", 120);
    aircraft.set("UP", 1);

    runner.update(aircraft);
    EXPECT_EQ(runner.state(), ProcedureState::Completed);
    EXPECT_FALSE(runner.nextOrderId().has_value());
}

TEST(ProcedureRunner, SecondaryAbortsWhenPossibleAndResetRestarts) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 50);
    runner.input(CrewInput::Primary, aircraft);

    EXPECT_EQ(phrases(runner.input(CrewInput::Secondary, aircraft).speech), (std::vector<std::string>{"PF:stop"}));
    EXPECT_EQ(runner.state(), ProcedureState::Aborted);

    aircraft.set("RESET", 1);
    runner.update(aircraft);
    EXPECT_EQ(runner.state(), ProcedureState::Running);
    EXPECT_EQ(runner.nextOrderId(), "go");
}

TEST(ProcedureRunner, SecondarySkipsThePendingOrderWhenNoAbort) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 95);
    runner.input(CrewInput::Primary, aircraft);
    runner.update(aircraft);  // "fast"

    EXPECT_TRUE(runner.input(CrewInput::Secondary, aircraft).speech.empty());
    EXPECT_EQ(runner.state(), ProcedureState::Completed);
}

TEST(ProcedureRunner, EarlyOrderIsAnsweredOnceWhateverTheNumberOfPresses) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 0);
    runner.input(CrewInput::Primary, aircraft);
    aircraft.set("SPEED", 85);
    runner.update(aircraft);

    EXPECT_EQ(phrases(runner.input(CrewInput::Primary, aircraft).speech), (std::vector<std::string>{"PF:up", "PM:tooSlow"}));
    for (int i = 0; i < 5; ++i) {
        EXPECT_TRUE(runner.input(CrewInput::Primary, aircraft).empty());
    }
    EXPECT_EQ(runner.currentStepId(), "up");
}

TEST(ProcedureRunner, EarlyOrderNeedsANewPressOnceItBecomesPossible) {
    ProcedureRunner runner(sampleProcedure());
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 0);
    runner.input(CrewInput::Primary, aircraft);
    aircraft.set("SPEED", 85);
    runner.update(aircraft);
    runner.input(CrewInput::Primary, aircraft);

    // possible now, but the pilot monitoring waits for the order
    aircraft.set("SPEED", 110);
    EXPECT_TRUE(runner.update(aircraft).empty());
    EXPECT_EQ(runner.currentStepId(), "up");
    EXPECT_EQ(phrases(runner.input(CrewInput::Primary, aircraft).speech), (std::vector<std::string>{"PF:up"}));
    EXPECT_EQ(runner.state(), ProcedureState::Completed);
}

TEST(ProcedureRunner, EarlyOrderIsAnsweredAgainOnceItWasExecutedOrChanged) {
    Procedure procedure = sampleProcedure();
    procedure.reset = {};
    ProcedureRunner runner(procedure);
    VariableSnapshot aircraft;
    aircraft.set("SPEED", 0);
    runner.input(CrewInput::Primary, aircraft);
    aircraft.set("SPEED", 95);
    runner.update(aircraft);
    runner.input(CrewInput::Primary, aircraft);

    // the pilot flying skips the order: nothing waits any more
    runner.input(CrewInput::Secondary, aircraft);
    EXPECT_EQ(runner.state(), ProcedureState::Completed);
    runner.reset();
    aircraft.set("SPEED", 0);
    runner.input(CrewInput::Primary, aircraft);
    aircraft.set("SPEED", 95);
    runner.update(aircraft);
    EXPECT_EQ(phrases(runner.input(CrewInput::Primary, aircraft).speech), (std::vector<std::string>{"PF:up", "PM:tooSlow"}));
}
