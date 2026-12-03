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
                   domain::Utterance::pm("gearUp").withActions(domain::oneGesture({domain::CockpitAction::keyEvent("GEAR_UP")}))});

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

TEST(SpeechQueue, GesturesOfAnUtteranceStartWithItAndTheNextOnesFollowAfterTheirPause) {
    test::FakeVoices voices;
    std::vector<std::pair<domain::TimeMs, std::string>> executed;
    domain::TimeMs now = 0;
    app::SpeechQueue queue(voices, [&executed, &now](const domain::CockpitActions& actions) {
        for (const auto& action : actions) {
            executed.emplace_back(now, action.name);
        }
    });
    app::Settings settings;

    queue.enqueue({domain::Utterance::pm("gearDownFlapsFifteen")
                       .withActions({domain::Gesture{{domain::CockpitAction::keyEvent("GEAR_DOWN")}, std::nullopt},
                                     domain::Gesture{{domain::CockpitAction::keyEvent("FLAPS_SET")}, 1500},
                                     domain::Gesture{{domain::CockpitAction::keyEvent("SPEEDBRAKE")}, 1000}})});
    for (now = 0; now <= 5000; now += 100) {
        queue.update(now, settings);
    }

    ASSERT_EQ(executed.size(), 3u);
    EXPECT_EQ(executed[0], (std::pair<domain::TimeMs, std::string>{0, "GEAR_DOWN"}));
    EXPECT_EQ(executed[1], (std::pair<domain::TimeMs, std::string>{1500, "FLAPS_SET"}));
    EXPECT_EQ(executed[2], (std::pair<domain::TimeMs, std::string>{2500, "SPEEDBRAKE"}));
}
