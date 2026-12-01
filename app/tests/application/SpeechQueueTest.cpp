#include <gtest/gtest.h>

#include "application/SpeechQueue.h"
#include "fakes/Fakes.h"

using namespace vc;

TEST(SpeechQueue, PhrasesArePlayedOneAfterTheOtherWithTheActionsWhenTheyStart) {
    test::FakeVoices voices;
    domain::CockpitActions executed;
    app::SpeechQueue queue(voices, [&executed](const domain::CockpitActions& actions) {
        executed.insert(executed.end(), actions.begin(), actions.end());
    });
    app::Settings settings;  // user captain (male), virtual first officer (female)

    queue.enqueue({domain::Utterance::pf("gearUp"),
                   domain::Utterance::pm("gearUp").withActions({domain::CockpitAction::keyEvent("GEAR_UP")})});

    queue.update(0, settings);
    EXPECT_EQ(voices.played, (std::vector<std::string>{"male:gearUp"}));
    EXPECT_TRUE(executed.empty());

    queue.update(1000, settings);  // still speaking (1000 ms + pause)
    EXPECT_EQ(voices.played.size(), 1u);

    queue.update(1250, settings);
    EXPECT_EQ(voices.played, (std::vector<std::string>{"male:gearUp", "female:gearUp"}));
    ASSERT_EQ(executed.size(), 1u);
    EXPECT_EQ(executed[0].name, "GEAR_UP");
}
