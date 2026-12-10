#include <gtest/gtest.h>

#include <algorithm>

#include "aircraft/b38m/B38mControls.h"
#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/checklists/B38mChecklists.h"
#include "application/voice/SpeechText.h"
#include "domain/ChecklistRunner.h"

using namespace vc;

namespace {

const domain::Checklist& checklistOf(const std::vector<domain::Checklist>& all, const std::string& id) {
    return *std::find_if(all.begin(), all.end(), [&id](const auto& c) { return c.id == id; });
}

const domain::ChecklistItem& itemOf(const domain::Checklist& checklist, const std::string& challenge) {
    return *std::find_if(checklist.items.begin(), checklist.items.end(),
                         [&challenge](const auto& i) { return i.challenge == challenge; });
}

/** Everything the grammar accepts for the item: the alternatives and their number forms */
std::vector<std::string> accepted(const domain::ChecklistItem& item, const domain::VariableReader& aircraft) {
    std::vector<std::string> result;
    for (const auto& text : item.spokenAlternatives(aircraft)) {
        for (auto& form : app::spokenVariants(text)) {
            result.push_back(std::move(form));
        }
    }
    return result;
}

bool contains(const std::vector<std::string>& list, const std::string& text) {
    return std::find(list.begin(), list.end(), text) != list.end();
}

}  // namespace

TEST(B38mChecklistVoice, TheLandingGearCanBeAnsweredAsTheCaptainSaysIt) {
    const auto checklists = b38m::normalChecklists();
    const auto& gear = itemOf(checklistOf(checklists, b38m::checklist::Landing), "clLandingGear");
    domain::VariableSnapshot aircraft;

    const auto words = accepted(gear, aircraft);
    EXPECT_TRUE(contains(words, "down three green"));
    EXPECT_TRUE(contains(words, "gear down three green"));
    EXPECT_TRUE(contains(words, "three green"));
    EXPECT_TRUE(contains(words, "gear down"));
}

TEST(B38mChecklistVoice, TheFlapsCanBeAnsweredWithTheValueAsTheCaptainSaysIt) {
    const auto checklists = b38m::normalChecklists();
    const auto& flaps = itemOf(checklistOf(checklists, b38m::checklist::Landing), "clFlaps");
    domain::VariableSnapshot aircraft;
    aircraft.set(b38m::var::FlapsHandleIndex, b38m::flaps::Thirty);

    // the response of the crew, digit by digit, is "flaps three zero green light"
    EXPECT_EQ(flaps.response(aircraft), (std::vector<domain::PhraseId>{"flaps", "numThree", "numZero", "greenLight"}));
    const auto words = accepted(flaps, aircraft);
    EXPECT_TRUE(contains(words, "flaps thirty"));
    EXPECT_TRUE(contains(words, "flaps three zero"));
    EXPECT_TRUE(contains(words, "flaps thirty green"));
    EXPECT_TRUE(contains(words, "thirty green light"));

    aircraft.set(b38m::var::FlapsHandleIndex, b38m::flaps::Fifteen);
    EXPECT_TRUE(contains(accepted(flaps, aircraft), "flaps fifteen"));
}

TEST(B38mChecklistVoice, TheFuelCanBeAnsweredWithoutTheUnit) {
    const auto checklists = b38m::normalChecklists();
    const auto& fuel = itemOf(checklistOf(checklists, b38m::checklist::BeforeStart), "clFuel");
    domain::VariableSnapshot aircraft;
    aircraft.set(b38m::var::FuelQuantity, 12430);

    const auto words = accepted(fuel, aircraft);
    EXPECT_TRUE(contains(words, "twelve thousand four hundred pumps on"));
    EXPECT_TRUE(contains(words, "twelve thousand four hundred kilograms"));
    EXPECT_TRUE(contains(words, "pumps on"));
}

TEST(B38mChecklistVoice, TheFlightInstrumentsCanBeAnsweredWithTheValuesOnly) {
    const auto checklists = b38m::normalChecklists();
    const auto& instruments = itemOf(checklistOf(checklists, b38m::checklist::BeforeStart), "clFlightInstruments");
    domain::VariableSnapshot aircraft;
    aircraft.set(b38m::var::Heading, 270);
    aircraft.set(b38m::var::Qnh, 1013);

    const auto words = accepted(instruments, aircraft);
    EXPECT_TRUE(contains(words, "heading two seven zero"));
    EXPECT_TRUE(contains(words, "two seven zero one zero one three"));
    EXPECT_TRUE(contains(words, "two seven zero altimeter one zero one three"));
}

TEST(B38mChecklistVoice, TheRunnerOffersTheAlternativesOnlyWhenTheCaptainResponds) {
    using namespace vc::domain;
    Checklist checklist{"test",
                        "TEST",
                        "testChecklist",
                        "testChecklistComplete",
                        {
                            {"Gear ... Down", "clGear", Responder::PilotFlying, respond("respDown"), {},
                             alsoSaid({"down three green"})},
                            {"Gear ... Up", "clGearUp", Responder::PilotMonitoring, respond("respUp"), {},
                             alsoSaid({"up"})},
                        }};
    ChecklistRunner runner;
    VariableSnapshot aircraft;
    EXPECT_TRUE(runner.expectedAlternatives(aircraft).empty());  // no checklist
    runner.start(checklist, Seat::FirstOfficer, aircraft);
    EXPECT_EQ(runner.expectedAlternatives(aircraft), (std::vector<std::string>{"down three green"}));
}
