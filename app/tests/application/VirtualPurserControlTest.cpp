// The policy that keeps the Virtual Purser of the aircraft off while the cabin crew is on (fake port, no network), and its
// wiring in the session.

#include <gtest/gtest.h>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/b38m/B38mModule.h"
#include "application/CrewSession.h"
#include "application/VirtualPurserControl.h"
#include "fakes/Fakes.h"

using namespace vc;

namespace {

/** The purser of the aircraft as a fake: its settings, what was written, and an answer that can be held back or fail */
class FakePurser : public app::VirtualPurserPort {
public:
    void readVirtualPurser(ReadDone done) override {
        ++reads;
        if (reachable) {
            done(settings);
        } else {
            done(std::nullopt);
        }
    }
    void writeVirtualPurser(std::vector<app::PurserSetting> written, WriteDone done) override {
        writes.push_back(written);
        done(apply(written));
    }
    bool writeVirtualPurserBlocking(const std::vector<app::PurserSetting>& written, int timeoutMs) override {
        blockingTimeouts.push_back(timeoutMs);
        return apply(written);
    }
    bool value(const std::string& key) const {
        for (const auto& s : settings) {
            if (s.key == key) {
                return s.on;
            }
        }
        return false;
    }

    std::vector<app::PurserSetting> settings{{"announcements", true}, {"doors", true}, {"lights", false}, {"fap", true}};
    bool reachable = true;
    int reads = 0;
    std::vector<std::vector<app::PurserSetting>> writes;
    std::vector<int> blockingTimeouts;

private:
    bool apply(const std::vector<app::PurserSetting>& written) {
        if (!reachable) {
            return false;
        }
        for (const auto& w : written) {
            for (auto& s : settings) {
                if (s.key == w.key) {
                    s.on = w.on;
                }
            }
        }
        return true;
    }
};

class VirtualPurserControlTest : public ::testing::Test {
protected:
    VirtualPurserControlTest()
        : control(purser, [this](bool warning, const std::string& text) { log.emplace_back(warning, text); }) {}

    void update(bool wanted, domain::TimeMs advance = 100) {
        now += advance;
        control.update(wanted, now);
    }
    int count(bool warning) const {
        int n = 0;
        for (const auto& [w, text] : log) {
            n += w == warning ? 1 : 0;
        }
        return n;
    }

    FakePurser purser;
    std::vector<std::pair<bool, std::string>> log;
    app::VirtualPurserControl control;
    domain::TimeMs now = 0;
};

}  // namespace

TEST_F(VirtualPurserControlTest, SwitchesOffOnlyWhatIsOnAndSaysSoOnce) {
    update(true);
    update(true);
    EXPECT_FALSE(purser.value("announcements"));
    EXPECT_FALSE(purser.value("doors"));
    EXPECT_FALSE(purser.value("fap"));
    EXPECT_FALSE(purser.value("lights"));
    ASSERT_EQ(purser.writes.size(), 1u);
    EXPECT_EQ(purser.writes[0].size(), 3u);  // "lights" was off: not written
    EXPECT_EQ(purser.reads, 1);              // once per episode
    ASSERT_EQ(log.size(), 1u);
    EXPECT_FALSE(log[0].first);
    EXPECT_EQ(log[0].second,
              "Fenix Virtual Purser: disabled while the Virtual Crew cabin crew is on (announcements, doors, FAP, "
              "cabin ready call)");
}

TEST_F(VirtualPurserControlTest, RestoresExactlyWhatWasOn) {
    update(true);
    update(false);
    EXPECT_TRUE(purser.value("announcements"));
    EXPECT_TRUE(purser.value("doors"));
    EXPECT_TRUE(purser.value("fap"));
    EXPECT_FALSE(purser.value("lights"));  // the user had it off: it stays off
    ASSERT_EQ(purser.writes.size(), 2u);
    EXPECT_EQ(purser.writes[1].size(), 3u);
    EXPECT_TRUE(control.switchedOff().empty());
    EXPECT_EQ(log.back().second, "Fenix Virtual Purser: restored");
    EXPECT_EQ(count(true), 0);
}

TEST_F(VirtualPurserControlTest, NothingToDoWhenTheCabinCrewWasNeverOn) {
    update(false);
    update(false);
    EXPECT_EQ(purser.reads, 0);
    EXPECT_TRUE(purser.writes.empty());
    EXPECT_TRUE(log.empty());
}

TEST_F(VirtualPurserControlTest, WhenEverythingIsAlreadyOffNothingIsWrittenOrRestored) {
    for (auto& s : purser.settings) {
        s.on = false;
    }
    update(true);
    update(false);
    EXPECT_TRUE(purser.writes.empty());
}

TEST_F(VirtualPurserControlTest, ItIsTriedAgainWhileTheAircraftDoesNotAnswerAndWarnsOnce) {
    purser.reachable = false;
    update(true);
    update(true);  // too soon: no new request
    EXPECT_EQ(purser.reads, 1);
    update(true, app::VirtualPurserControl::RETRY_MS);
    EXPECT_EQ(purser.reads, 2);
    update(true, app::VirtualPurserControl::RETRY_MS);
    EXPECT_EQ(purser.reads, 3);
    EXPECT_EQ(count(true), 1);  // one warning for the whole episode
    EXPECT_TRUE(purser.value("announcements"));

    purser.reachable = true;  // the Fenix has loaded
    update(true, app::VirtualPurserControl::RETRY_MS);
    EXPECT_FALSE(purser.value("announcements"));
    EXPECT_FALSE(purser.value("doors"));
    update(true, app::VirtualPurserControl::RETRY_MS);
    EXPECT_EQ(purser.reads, 4);  // done: no more requests
}

TEST_F(VirtualPurserControlTest, ABrokenWriteKeepsWhatItMayHaveChangedAndRestoresItLater) {
    struct Flaky final : FakePurser {
        void writeVirtualPurser(std::vector<app::PurserSetting> written, WriteDone done) override {
            const bool fail = failNext;
            failNext = false;
            if (fail) {
                for (auto& w : written) {  // changed, but the answer got lost
                    for (auto& s : settings) {
                        s.on = s.key == w.key ? w.on : s.on;
                    }
                }
                done(false);
                return;
            }
            FakePurser::writeVirtualPurser(std::move(written), std::move(done));
        }
        bool failNext = true;
    } flaky;
    std::vector<std::pair<bool, std::string>> lines;
    app::VirtualPurserControl flakyControl(flaky, [&lines](bool warning, const std::string& text) {
        lines.emplace_back(warning, text);
    });
    domain::TimeMs t = 100;
    flakyControl.update(true, t);
    EXPECT_EQ(flakyControl.switchedOff().size(), 3u);
    t += app::VirtualPurserControl::RETRY_MS;
    flakyControl.update(true, t);  // reads all off now, remembers the same three
    EXPECT_EQ(flakyControl.switchedOff().size(), 3u);
    t += 100;
    flakyControl.update(false, t);
    EXPECT_TRUE(flaky.value("announcements"));
    EXPECT_TRUE(flaky.value("doors"));
    EXPECT_TRUE(flaky.value("fap"));
    EXPECT_FALSE(flaky.value("lights"));
}

TEST_F(VirtualPurserControlTest, ARestoreThatFailsIsTriedAgainThenGivenUpWithAWarning) {
    update(true);
    purser.reachable = false;  // the Fenix has gone
    update(false);
    EXPECT_FALSE(control.switchedOff().empty());
    for (int i = 0; i < 6 && !control.switchedOff().empty(); ++i) {
        update(false, 2000);
    }
    EXPECT_TRUE(control.switchedOff().empty());
    EXPECT_EQ(count(true), 1);
    EXPECT_NE(log.back().second.find("could not be restored"), std::string::npos);
}

TEST_F(VirtualPurserControlTest, ToggledAgainItSwitchesOffAgainWithTheCurrentValues) {
    update(true);
    update(false);
    purser.settings[1].on = false;  // the user switched "doors" off meanwhile
    update(true);
    EXPECT_FALSE(purser.value("announcements"));
    update(false);
    EXPECT_TRUE(purser.value("announcements"));
    EXPECT_FALSE(purser.value("doors"));  // it was off when we took over: it stays off
}

TEST_F(VirtualPurserControlTest, ShutdownRestoresSynchronouslyWithTheShortTimeout) {
    update(true);
    control.shutdown();
    ASSERT_EQ(purser.blockingTimeouts.size(), 1u);
    EXPECT_EQ(purser.blockingTimeouts[0], app::VirtualPurserControl::SHUTDOWN_TIMEOUT_MS);
    EXPECT_LE(purser.blockingTimeouts[0], 1000);
    EXPECT_TRUE(purser.value("announcements"));
    EXPECT_TRUE(control.switchedOff().empty());
    control.shutdown();  // again: nothing more
    EXPECT_EQ(purser.blockingTimeouts.size(), 1u);
}

TEST_F(VirtualPurserControlTest, ShutdownWithoutAnythingSwitchedOffWritesNothing) {
    control.shutdown();
    EXPECT_TRUE(purser.blockingTimeouts.empty());
}

TEST_F(VirtualPurserControlTest, ShutdownWithAGoneAircraftWarnsAndDoesNotHang) {
    update(true);
    purser.reachable = false;
    control.shutdown();
    EXPECT_EQ(count(true), 1);
    EXPECT_TRUE(control.switchedOff().empty());
}

// --- in the session -------------------------------------------------------------------------------------------------

namespace {

class SessionPurserTest : public ::testing::Test {
protected:
    SessionPurserTest() {
        settings.stored.cabinCrew = true;
        settings.stored.dispatcher = false;
        registry.add(std::make_unique<b38m::B38mModule>());
        registry.add(std::make_unique<a32x::A32xModule>());
        session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
        session->attachVirtualPurser(&purser, "a32x");
        simulator.identity = fenix();
    }

    static app::AircraftIdentity fenix() {
        return app::AircraftIdentity{"ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text", "FenixA320 CFM SL"};
    }
    void tick(domain::TimeMs advanceMs = 100) {
        clock.now += advanceMs;
        session->tick();
    }
    void setCabinCrew(bool on) {
        auto changed = settings.stored;
        changed.cabinCrew = on;
        session->updateSettings(changed);
        tick();
        tick();
    }

    test::FakeSimulator simulator;
    test::FakeButtonInput buttons;
    test::FakeVoices voices;
    test::MemorySettings settings;
    test::FakeClock clock;
    app::AircraftRegistry registry;
    FakePurser purser;
    std::unique_ptr<app::CrewSession> session;
};

}  // namespace

TEST_F(SessionPurserTest, SwitchedOffWithTheFenixAndTheCabinCrewAndLoggedInTheSession) {
    tick();
    tick();
    EXPECT_FALSE(purser.value("announcements"));
    bool logged = false;
    for (const auto& entry : session->status().log) {
        logged = logged || entry.text.starts_with("Fenix Virtual Purser: disabled while the Virtual Crew cabin crew is on");
    }
    EXPECT_TRUE(logged);
}

TEST_F(SessionPurserTest, TheCabinCrewSettingTurnedOffRestoresItAndTurnedOnSwitchesItOffAgain) {
    tick();
    tick();
    setCabinCrew(false);
    EXPECT_TRUE(purser.value("announcements"));
    EXPECT_TRUE(purser.value("fap"));
    setCabinCrew(true);
    EXPECT_FALSE(purser.value("announcements"));
}

TEST_F(SessionPurserTest, WithTheCabinCrewOffTheFenixPurserIsLeftAlone) {
    settings.stored.cabinCrew = false;
    session = std::make_unique<app::CrewSession>(simulator, voices, settings, clock, registry, &buttons);
    session->attachVirtualPurser(&purser, "a32x");
    tick();
    tick();
    EXPECT_EQ(purser.reads, 0);
    EXPECT_TRUE(purser.value("announcements"));
}

TEST_F(SessionPurserTest, AnotherAircraftRestoresAndOnlyTheFenixSwitchesItOff) {
    simulator.identity = app::AircraftIdentity{"TT:ATCCOM.AC_MODEL_B38M.0.text", "BOEING", "Boeing 737 MAX 8"};
    tick();
    tick();
    EXPECT_EQ(purser.reads, 0);  // not the Fenix

    simulator.identity = fenix();
    tick();
    tick();
    EXPECT_FALSE(purser.value("announcements"));

    simulator.identity = app::AircraftIdentity{"TT:ATCCOM.AC_MODEL_B38M.0.text", "BOEING", "Boeing 737 MAX 8"};
    tick();
    tick();
    EXPECT_TRUE(purser.value("announcements"));
}

TEST_F(SessionPurserTest, TheGatewayThatAnswersLaterIsTriedAgain) {
    purser.reachable = false;
    tick();
    EXPECT_TRUE(purser.value("announcements"));
    purser.reachable = true;
    tick(app::VirtualPurserControl::RETRY_MS);
    tick();
    EXPECT_FALSE(purser.value("announcements"));
}

TEST_F(SessionPurserTest, TheSimulatorGoingAwayRestoresIt) {
    tick();
    tick();
    simulator.connection = app::ConnectionState::Disconnected;
    simulator.identity.reset();
    tick();
    tick();
    EXPECT_TRUE(purser.value("announcements"));
}

TEST_F(SessionPurserTest, ShutdownRestoresIt) {
    tick();
    tick();
    session->shutdown();
    EXPECT_TRUE(purser.value("announcements"));
    EXPECT_EQ(purser.blockingTimeouts.size(), 1u);
}
