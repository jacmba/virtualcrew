#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "application/ports/FlightPlanPort.h"

namespace vc::test {

/** Flight plan source of the tests: answers at once (`autoAnswer`) or when the test says so */
class FakeFlightPlanPort final : public app::FlightPlanPort {
public:
    void fetchLatest(const std::string& username, std::function<void(app::FlightPlanResult)> done) override {
        usernames.push_back(username);
        if (autoAnswer) {
            done(*autoAnswer);
        } else {
            pending.push_back(std::move(done));
        }
    }

    /** Answers the oldest fetch that is waiting */
    void answer(app::FlightPlanResult result) {
        auto done = std::move(pending.front());
        pending.erase(pending.begin());
        done(std::move(result));
    }

    std::vector<std::string> usernames;
    std::vector<std::function<void(app::FlightPlanResult)>> pending;
    std::optional<app::FlightPlanResult> autoAnswer;
};

}  // namespace vc::test
