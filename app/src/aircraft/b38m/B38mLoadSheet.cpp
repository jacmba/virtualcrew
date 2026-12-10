#include "B38mLoadSheet.h"

#include <algorithm>
#include <cmath>

namespace vc::b38m {

namespace {

/** A MTOW of the simulator below this is not a weight of the 737-8 */
constexpr double MIN_PLAUSIBLE_MTOW = 50000.0;

}  // namespace

double approximateStabTrim(double macPercent) {
    const double units = 8.7 - 0.185 * macPercent;
    return std::clamp(std::round(units * 4.0) / 4.0, 0.25, 8.5);
}

app::crew::LoadSheetProfile loadSheetProfile() {
    app::crew::LoadSheetProfile profile;
    profile.aircraftType = "B737-8";
    profile.maxZeroFuelWeight = limits::MaxZeroFuelWeight;
    profile.maxLandingWeight = limits::MaxLandingWeight;
    profile.maxTakeoffWeight = limits::MaxTakeoffWeight;
    profile.minPlausibleMtow = MIN_PLAUSIBLE_MTOW;
    profile.passengerWeight = limits::PassengerWeight;
    profile.stabTrim = &approximateStabTrim;
    return profile;
}

domain::LoadSheet buildLoadSheet(const domain::VariableReader& aircraft) {
    return app::crew::buildLoadSheet(aircraft, loadSheetProfile());
}

}  // namespace vc::b38m
