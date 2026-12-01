#include "B38mModule.h"

#include <algorithm>
#include <cctype>

#include "B38mControls.h"
#include "B38mSop.h"
#include "B38mVariables.h"
#include "briefing/B38mBriefing.h"

namespace vc::b38m {

namespace {

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

app::VariableSpec spec(std::string_view name, const char* unit) {
    return {std::string(name), unit};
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
        spec(var::OnGround, "bool"),
        spec(var::IndicatedAirspeed, "knots"),
        spec(var::GroundSpeed, "knots"),
        spec(var::VerticalSpeed, "feet per minute"),
        spec(var::RadioAltitude, "feet"),
        spec(var::IndicatedAltitude, "feet"),
        spec(var::SelectedAltitude, "feet"),
        spec(var::Heading, "degrees"),
        spec(var::GearHandleDown, "bool"),
        spec(var::FlapsHandleIndex, "number"),
        spec(var::SpeedbrakeArmed, "bool"),
        spec(var::SpeedbrakeHandle, "percent"),
        spec(var::ParkingBrake, "bool"),
        spec(var::Throttle1, "percent"),
        spec(var::Throttle2, "percent"),
        spec(var::Engine1Combustion, "bool"),
        spec(var::Engine2Combustion, "bool"),
        spec(var::Engine1Starter, "bool"),
        spec(var::Engine2Starter, "bool"),
        spec(var::Engine1N2, "percent"),
        spec(var::Engine2N2, "percent"),
        spec(var::Engine1Reverser, "percent"),
        spec(var::Engine2Reverser, "percent"),
        spec(var::ApuRpm, "percent"),
        spec(var::BeaconLight, "bool"),
        spec(var::StrobeLight, "bool"),
        spec(var::LandingLight, "bool"),
        spec(var::TaxiLight, "bool"),
        spec(var::ProbeHeat, "bool"),
        spec(var::SeatBelts, "bool"),
        spec(var::Transponder, "number"),
        spec(var::FuelQuantity, "kilograms"),
        spec(var::EngineAntiIce, "bool"),
        spec(var::Qnh, "millibars"),
        spec(var::YokeY, "position"),
        spec(var::YokeX, "position"),
        spec(var::RudderPedal, "position"),
        spec(var::LocalizerReceived, "bool"),
        spec(var::GlideslopeReceived, "bool"),
        spec(var::LocalizerDeviation, "number"),
        spec(var::GlideslopeDeviation, "number"),
        spec(var::V1, "knots"),
        spec(var::VR, "knots"),
        spec(var::V2, "knots"),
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

std::vector<app::TestAction> B38mModule::testActions() const {
    return {
        {"landingLightsOn", "Landing lights ON", controls::landingLights(true)},
        {"landingLightsOff", "Landing lights OFF", controls::landingLights(false)},
        {"strobesOn", "Strobe lights ON", controls::strobeLights(true)},
        {"strobesOff", "Strobe lights OFF", controls::strobeLights(false)},
        {"taxiLightOn", "Taxi light ON", controls::taxiLight(true)},
        {"taxiLightOff", "Taxi light OFF", controls::taxiLight(false)},
        {"probeHeatOn", "Probe heat ON", controls::probeHeat(true)},
        {"probeHeatOff", "Probe heat OFF", controls::probeHeat(false)},
        {"flapsFive", "Flaps 5", controls::flaps(flaps::Five)},
        {"flapsUp", "Flaps UP", controls::flaps(flaps::Up)},
        {"speedbrakeArm", "Speedbrake ARM", controls::speedbrakeArm(true)},
        {"speedbrakeDisarm", "Speedbrake DOWN", controls::speedbrakeArm(false)},
        {"transponderTaRa", "Transponder TA/RA", controls::transponderTaRa(true)},
        {"transponderStby", "Transponder STBY", controls::transponderTaRa(false)},
        {"apuStart", "APU START", controls::apuStart()},
    };
}

std::vector<app::BriefingField> B38mModule::briefingFields(domain::BriefingKind kind,
                                                           const domain::VariableReader& aircraft) const {
    return b38m::briefingFields(kind, aircraft);
}

}  // namespace vc::b38m
