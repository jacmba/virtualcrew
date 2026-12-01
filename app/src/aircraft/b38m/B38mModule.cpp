#include "B38mModule.h"

#include <algorithm>
#include <cctype>

#include "B38mSop.h"
#include "B38mVariables.h"

namespace vc::b38m {

namespace {

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

}  // namespace

bool B38mModule::matches(const app::AircraftIdentity& aircraft) const {
    // ATC MODEL may be the ICAO designator or a localisation key containing it
    const std::string model = upper(aircraft.atcModel);
    const std::string title = upper(aircraft.title);
    return model.find("B38M") != std::string::npos ||
           (title.find("737") != std::string::npos && title.find("MAX") != std::string::npos);
}

std::vector<app::VariableSpec> B38mModule::variables() const {
    return {
        {std::string(var::OnGround), "bool"},
        {std::string(var::IndicatedAirspeed), "knots"},
        {std::string(var::GroundSpeed), "knots"},
        {std::string(var::VerticalSpeed), "feet per minute"},
        {std::string(var::RadioAltitude), "feet"},
        {std::string(var::IndicatedAltitude), "feet"},
        {std::string(var::GearHandleDown), "bool"},
        {std::string(var::FlapsHandleIndex), "number"},
        {std::string(var::ParkingBrake), "bool"},
        {std::string(var::Throttle1), "percent"},
        {std::string(var::Throttle2), "percent"},
        {std::string(var::Engine1Combustion), "bool"},
        {std::string(var::Engine2Combustion), "bool"},
        {std::string(var::V1), "knots"},
        {std::string(var::VR), "knots"},
        {std::string(var::V2), "knots"},
    };
}

std::unique_ptr<domain::Sop> B38mModule::createSop() const {
    return std::make_unique<B38mSop>();
}

std::vector<app::AircraftOption> B38mModule::options() const {
    return {
        {"ssrPolicy",
         "SSR policy",
         {{"vatsim", "VATSIM: TA/RA before start, STBY at the parking"},
          {"ivao", "IVAO: TA/RA at the line-up, STBY after landing"}},
         "vatsim"},
    };
}

}  // namespace vc::b38m
