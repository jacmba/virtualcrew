#include <gtest/gtest.h>

#include "domain/ChecklistRunner.h"
#include "fakes/Fakes.h"

using namespace vc::domain;
using vc::test::phrases;

namespace {

Checklist sampleChecklist() {
    return Checklist{
        "beforeStart",
        "BEFORE START",
        "beforeStartChecklist",
        "beforeStartChecklistComplete",
        {
            {"Flight deck door ... Closed and locked", "clDoor", Responder::Captain, respond("respClosedAndLocked"),
             {}},
            {"Fuel ... __ kg", "clFuel", Responder::PilotMonitoring, respond("respChecked"),
             [](const VariableReader& a) { return a.isOn("FUEL_OK"); }},
            {"Beacon ... On", "clBeacon", Responder::Both, respond("respOn"),
             [](const VariableReader& a) { return a.isOn("BEACON"); }},
        },
    };
}

}  // namespace

TEST(ChecklistRunner, PilotFlyingRequestsAndPilotMonitoringReadsTheFirstChallenge) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    const auto output = runner.start(sampleChecklist(), Seat::FirstOfficer, aircraft);

    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PF:beforeStartChecklist", "PM:clDoor"}));
    EXPECT_EQ(runner.step(), ChecklistStep::AwaitingResponse);
}

TEST(ChecklistRunner, ItemsOfThePilotMonitoringAreAnsweredOnceVerified) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    runner.start(sampleChecklist(), Seat::FirstOfficer, aircraft);

    // the captain (user, PF) answers; the fuel is not verified yet: discrepancy, the PM waits
    auto output = runner.input(CrewInput::Primary, aircraft);
    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PF:respClosedAndLocked", "PM:clFuel"}));
    EXPECT_EQ(runner.step(), ChecklistStep::Discrepancy);

    aircraft.set("FUEL_OK", 1);
    output = runner.update(aircraft);
    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PM:respChecked", "PM:clBeacon"}));
    EXPECT_EQ(runner.step(), ChecklistStep::AwaitingResponse);
}

TEST(ChecklistRunner, CaptainItemsAreAnsweredByTheVirtualCaptain) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    aircraft.set("FUEL_OK", 1);
    const auto output = runner.start(sampleChecklist(), Seat::Captain, aircraft);

    EXPECT_EQ(phrases(output.speech),
              (std::vector<std::string>{"PF:beforeStartChecklist", "PM:clDoor", "PM:respClosedAndLocked", "PM:clFuel",
                                        "PM:respChecked", "PM:clBeacon"}));
}

TEST(ChecklistRunner, BothItemIsConfirmedByThePilotMonitoringAndTheChecklistCompletes) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    aircraft.set("FUEL_OK", 1);
    aircraft.set("BEACON", 1);
    runner.start(sampleChecklist(), Seat::FirstOfficer, aircraft);
    runner.input(CrewInput::Primary, aircraft);

    const auto output = runner.input(CrewInput::Primary, aircraft);
    EXPECT_EQ(phrases(output.speech),
              (std::vector<std::string>{"PF:respOn", "PM:respOn", "PM:beforeStartChecklistComplete"}));
    EXPECT_FALSE(runner.running());
    EXPECT_EQ(runner.takeCompleted(), "beforeStart");
}

TEST(ChecklistRunner, DiscrepancyOnAnItemOfThePilotFlyingIsAnnounced) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    aircraft.set("FUEL_OK", 1);
    runner.start(sampleChecklist(), Seat::FirstOfficer, aircraft);
    runner.input(CrewInput::Primary, aircraft);

    const auto output = runner.input(CrewInput::Primary, aircraft);
    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PF:respOn", "PM:pleaseCheck"}));
    EXPECT_EQ(runner.step(), ChecklistStep::Discrepancy);

    aircraft.set("BEACON", 1);
    EXPECT_EQ(phrases(runner.update(aircraft).speech),
              (std::vector<std::string>{"PM:respOn", "PM:beforeStartChecklistComplete"}));
}

TEST(ChecklistRunner, SecondaryStopsTheChecklistWithoutCompletingIt) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    runner.start(sampleChecklist(), Seat::FirstOfficer, aircraft);
    runner.input(CrewInput::Secondary, aircraft);

    EXPECT_FALSE(runner.running());
    EXPECT_FALSE(runner.takeCompleted().has_value());
}

TEST(ChecklistRunner, SecondarySkipsAnItemInDiscrepancy) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    aircraft.set("FUEL_OK", 1);
    runner.start(sampleChecklist(), Seat::FirstOfficer, aircraft);
    runner.input(CrewInput::Primary, aircraft);
    runner.input(CrewInput::Primary, aircraft);
    ASSERT_EQ(runner.step(), ChecklistStep::Discrepancy);

    // the beacon is never verified: the secondary button skips it and the checklist completes
    const auto output = runner.input(CrewInput::Secondary, aircraft);
    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PM:beforeStartChecklistComplete"}));
    EXPECT_FALSE(runner.running());
    EXPECT_EQ(runner.takeCompleted(), "beforeStart");
}

TEST(ChecklistRunner, SecondarySkipsAnItemOfThePilotMonitoringInDiscrepancy) {
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    runner.start(sampleChecklist(), Seat::FirstOfficer, aircraft);
    runner.input(CrewInput::Primary, aircraft);
    ASSERT_EQ(runner.step(), ChecklistStep::Discrepancy);

    const auto output = runner.input(CrewInput::Secondary, aircraft);
    EXPECT_EQ(phrases(output.speech), (std::vector<std::string>{"PM:clBeacon"}));
    EXPECT_EQ(runner.step(), ChecklistStep::AwaitingResponse);
}
