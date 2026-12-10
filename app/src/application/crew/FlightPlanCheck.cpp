#include "FlightPlanCheck.h"

#include <algorithm>
#include <cctype>

namespace vc::app::crew {

namespace {

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

std::string family(const std::string& icao) {
    const std::string code = upper(icao);
    for (const char* prefix : {"B37", "B38", "B39", "B3X", "B73"}) {
        if (code.rfind(prefix, 0) == 0) {
            return "B737";
        }
    }
    for (const char* prefix : {"A31", "A32", "A18", "A19", "A20", "A21"}) {
        if (code.rfind(prefix, 0) == 0) {
            return "A320";
        }
    }
    return code.substr(0, 3);
}

}  // namespace

std::string aircraftIcaoOf(const std::string& atcModel) {
    const std::string marker = "AC_MODEL_";
    const std::string text = upper(atcModel);
    if (const auto at = text.find(marker); at != std::string::npos) {
        const auto start = at + marker.size();
        const auto end = text.find('.', start);
        return text.substr(start, end == std::string::npos ? std::string::npos : end - start);
    }
    if (text.find(':') != std::string::npos || text.find(' ') != std::string::npos || text.size() > 5) {
        return {};  // not an ICAO code
    }
    return text;
}

bool sameAircraftFamily(const std::string& icaoA, const std::string& icaoB) {
    return family(icaoA) == family(icaoB);
}

bool flightPlanUsable(const domain::FlightPlan& plan, long long nowUnix, const std::string& loadedIcao,
                      std::string& reason) {
    if (!plan.generatedUnix) {
        reason = "the plan has no generation time";
        return false;
    }
    const long long age = nowUnix - *plan.generatedUnix;
    if (age > FLIGHT_PLAN_MAX_AGE_S) {
        reason = "the plan is " + std::to_string(age / 3600) + " hours old";
        return false;
    }
    if (!loadedIcao.empty() && !plan.aircraftIcao.empty() && !sameAircraftFamily(plan.aircraftIcao, loadedIcao)) {
        reason = "the plan is for a " + plan.aircraftIcao + ", the aircraft is a " + loadedIcao;
        return false;
    }
    return true;
}

}  // namespace vc::app::crew
