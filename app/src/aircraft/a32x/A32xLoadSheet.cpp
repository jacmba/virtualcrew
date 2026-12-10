#include "A32xLoadSheet.h"

namespace vc::a32x {

app::crew::LoadSheetProfile loadSheetProfile(Variant variant) {
    app::crew::LoadSheetProfile profile;
    profile.passengerWeight = limits::PassengerWeight;
    switch (variant) {
        case Variant::A319:
            profile.aircraftType = "A319";
            profile.maxZeroFuelWeight = limits::A319MaxZeroFuelWeight;
            profile.maxLandingWeight = limits::A319MaxLandingWeight;
            profile.maxTakeoffWeight = limits::A319MaxTakeoffWeight;
            profile.minPlausibleMtow = 60000.0;
            break;
        case Variant::A321:
            profile.aircraftType = "A321";
            profile.maxZeroFuelWeight = limits::A321MaxZeroFuelWeight;
            profile.maxLandingWeight = limits::A321MaxLandingWeight;
            profile.maxTakeoffWeight = limits::A321MaxTakeoffWeight;
            profile.minPlausibleMtow = 80000.0;
            break;
        case Variant::A320:
            profile.aircraftType = "A320";
            profile.maxZeroFuelWeight = limits::A320MaxZeroFuelWeight;
            profile.maxLandingWeight = limits::A320MaxLandingWeight;
            profile.maxTakeoffWeight = limits::A320MaxTakeoffWeight;
            profile.minPlausibleMtow = 65000.0;
            break;
    }
    return profile;
}

Variant variantOf(int aircraftType) {
    switch (aircraftType) {
        case 2: return Variant::A319;
        case 4: return Variant::A321;
        default: return Variant::A320;
    }
}

}  // namespace vc::a32x
