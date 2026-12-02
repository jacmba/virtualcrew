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
        spec(var::PressureAltitude, "feet"),
        spec(var::TimeOfDay, "enum"),
        spec(var::Heading, "degrees"),
        spec(var::HeadingBug, "degrees"),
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
        spec(var::PositionLight, "number"),
        spec(var::LandingLightLeft, "number"),
        spec(var::LandingLightRight, "number"),
        spec(var::ApuSwitch, "number"),
        spec(var::EmergencyExitLights, "number"),
        spec(var::EmergencyExitLightsCover, "number"),
        spec(var::TaxiLight, "number"),
        spec(var::WingLight, "number"),
        spec(var::WheelWellLight, "number"),
        spec(var::ProbeHeatA, "number"),
        spec(var::ProbeHeatB, "number"),
        spec(var::WindowHeatLeftSide, "number"),
        spec(var::WindowHeatLeftForward, "number"),
        spec(var::WindowHeatRightForward, "number"),
        spec(var::WindowHeatRightSide, "number"),
        spec(var::HydEngine1Pump, "number"),
        spec(var::HydElectric1Pump, "number"),
        spec(var::HydElectric2Pump, "number"),
        spec(var::HydEngine2Pump, "number"),
        spec(var::Battery, "number"),
        spec(var::BatteryCover, "number"),
        spec(var::GroundPower, "number"),
        spec(var::CabinUtility, "number"),
        spec(var::IfePassengerSeats, "number"),
        spec(var::EngineStartSwitch1, "number"),
        spec(var::EngineStartSwitch2, "number"),
        spec(var::WingAntiIce, "number"),
        spec(var::EngineAntiIce1, "number"),
        spec(var::EngineAntiIce2, "number"),
        spec(var::IrsLeft, "number"),
        spec(var::IrsRight, "number"),
        spec(var::FlightAltitude, "number"),
        spec(var::LandingAltitude, "number"),
        spec(var::XpdrMode, "number"),
        spec(var::TcasOrientation, "number"),
        spec(var::XpdrOperatingMode, "number"),
        spec(var::SpeedbrakeLever, "number"),
        spec(var::Autobrake, "number"),
        spec(var::RunwayTurnoffLeft, "number"),
        spec(var::RunwayTurnoffRight, "number"),
        spec(var::SeatBelts, "bool"),
        spec(var::FuelQuantity, "kilograms"),
        spec(var::Qnh, "millibars"),
        spec(var::QnhFirstOfficer, "millibars"),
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
        {"positionStrobe", "Position lights STROBE & STEADY", controls::positionLight(positionLight::StrobeAndSteady)},
        {"positionSteady", "Position lights STEADY", controls::positionLight(positionLight::Steady)},
        {"positionOff", "Position lights OFF", controls::positionLight(positionLight::Off)},
        {"taxiLightOn", "Taxi light ON", controls::taxiLight(true)},
        {"taxiLightOff", "Taxi light OFF", controls::taxiLight(false)},
        {"runwayTurnoffOn", "Runway turnoff lights ON", controls::runwayTurnoffLights(true)},
        {"runwayTurnoffOff", "Runway turnoff lights OFF", controls::runwayTurnoffLights(false)},
        {"wingLightsOn", "Wing lights ON", controls::wingLights(true)},
        {"wingLightsOff", "Wing lights OFF", controls::wingLights(false)},
        {"wheelWellOn", "Wheel well lights ON", controls::wheelWellLights(true)},
        {"wheelWellOff", "Wheel well lights OFF", controls::wheelWellLights(false)},
        {"windowHeatOn", "Window heat ON", controls::windowHeat(true)},
        {"windowHeatOff", "Window heat OFF", controls::windowHeat(false)},
        {"elecHydOn", "Electric hydraulic pumps ON", controls::electricHydraulicPumps(true)},
        {"elecHydOff", "Electric hydraulic pumps OFF", controls::electricHydraulicPumps(false)},
        {"engHydOn", "Engine hydraulic pumps ON", controls::engineHydraulicPumps(true)},
        {"engHydOff", "Engine hydraulic pumps OFF", controls::engineHydraulicPumps(false)},
        {"batteryOn", "Battery ON (guard closed)", controls::battery(true)},
        {"groundPowerOn", "Ground power ON", controls::groundPowerOn()},
        {"cabUtilOn", "CAB/UTIL and IFE/PASS SEATS ON", controls::cabinPower(true)},
        {"cabUtilOff", "CAB/UTIL and IFE/PASS SEATS OFF", controls::cabinPower(false)},
        {"startSwitchesOff", "Engine start switches OFF", controls::engineStartSwitches(ignition::Off)},
        {"startSwitchesCont", "Engine start switches CONT", controls::engineStartSwitches(ignition::Continuous)},
        {"antiIceEngWing", "Engine and wing anti-ice ON", controls::antiIce(antiIce::EngineAndWing)},
        {"antiIceOff", "Engine and wing anti-ice OFF", controls::antiIce(antiIce::Off)},
        {"fireTestPush", "Fire detection test OVHT/FIRE (press)", controls::selector(var::FireDetectionTest, test::FireOverheatFire)},
        {"fireTestRelease", "Fire detection test (release)", controls::selector(var::FireDetectionTest, test::FireNeutral)},
        {"stallTestPush", "Stall warning test 1 (press)", controls::selector(var::StallWarningTest1, test::Pushed)},
        {"stallTestRelease", "Stall warning test 1 (release)", controls::selector(var::StallWarningTest1, test::Released)},
        {"lightsTest", "Master lights TEST", controls::selector(var::MasterLights, test::LightsTest)},
        {"lightsBright", "Master lights BRT", controls::selector(var::MasterLights, test::LightsBright)},
        {"irsNav", "IRS NAV", controls::irs(irs::Nav)},
        {"irsOff", "IRS OFF", controls::irs(irs::Off)},
        {"pressurization", "Pressurization FLT ALT 35000, LAND ALT 0", controls::pressurization(35000, 0)},
        {"autobrakeRto", "Autobrake RTO", controls::autobrake(autobrake::Rto)},
        {"autobrakeTwo", "Autobrake 2", controls::autobrake(autobrake::Two)},
        {"fmcLegs", "CDU (first officer) LEGS", controls::fmcLegsPage(domain::Seat::FirstOfficer)},
        {"probeHeatOn", "Probe heat ON", controls::probeHeat(true)},
        {"probeHeatOff", "Probe heat OFF", controls::probeHeat(false)},
        {"flapsFive", "Flaps 5", controls::flaps(flaps::Five)},
        {"flapsUp", "Flaps UP", controls::flaps(flaps::Up)},
        {"speedbrakeArm", "Speedbrake ARM", controls::speedbrakeArm(true)},
        {"speedbrakeDisarm", "Speedbrake DOWN", controls::speedbrakeArm(false)},
        {"transponderTaRa", "Transponder TA/RA", controls::transponderTaRa(true)},
        {"transponderStby", "Transponder STBY", controls::transponderTaRa(false)},
        // the flows hold START for 3 s: the spring-loaded switch returns to ON in the simulator, one action set
        // cannot hold it
        {"apuStart", "APU START", controls::apuStart()},
        {"apuOff", "APU OFF", controls::apuOff()},
        {"exitLightsArmed", "Emergency exit lights ARMED (guard closed)", controls::emergencyExitLights(exitLights::Armed)},
        {"exitLightsOff", "Emergency exit lights OFF (guard open)", controls::emergencyExitLights(exitLights::Off)},
        {"mcpAltitude", "MCP altitude 5000", controls::mcpAltitude(5000)},
        {"headingBug", "Heading bug 270", controls::headingBug(270)},
        {"altimeters", "Altimeters 1013 hPa", controls::altimeters(1013.0)},
    };
}

std::vector<app::BriefingField> B38mModule::briefingFields(domain::BriefingKind kind,
                                                           const domain::VariableReader& aircraft) const {
    return b38m::briefingFields(kind, aircraft);
}

}  // namespace vc::b38m
