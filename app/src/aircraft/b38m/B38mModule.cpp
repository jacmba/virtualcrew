#include "B38mModule.h"

#include <algorithm>
#include <cctype>

#include "B38mAutoflight.h"
#include "B38mControls.h"
#include "B38mSop.h"
#include "B38mVariables.h"
#include "application/crew/CrewVariables.h"
#include "briefing/B38mBriefing.h"
#include "briefing/B38mSpokenBriefing.h"
#include "briefing/B38mSpokenBriefingEs.h"

namespace vc::b38m {

namespace {

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

/** The test actions are executed at once, whatever the gestures */
domain::CockpitActions flat(const domain::Gestures& gestures) {
    return domain::flatten(gestures);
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
    std::vector<app::VariableSpec> list = {
        spec(var::OnGround, "bool"),
        spec(var::IndicatedAirspeed, "knots"),
        spec(var::GroundSpeed, "knots"),
        spec(var::VerticalSpeed, "feet per minute"),
        spec(var::RadioAltitude, "feet"),
        spec(var::IndicatedAltitude, "feet"),
        spec(var::SelectedAltitude, "feet"),
        spec(var::McpAltitude, "number"),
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
        spec(var::YawDamper, "number"),
        spec(var::NoSmoking, "number"),
        spec(var::FastenBelts, "number"),
        spec(var::LogoLight, "number"),
        spec(var::Course1, "number"),
        spec(var::Course2, "number"),
        spec(var::FlightDirector1, "number"),
        spec(var::FlightDirector2, "number"),
        spec(var::Autothrottle, "number"),
        spec(var::Lnav, "number"),
        spec(var::McpSpeed, "number"),
        spec(var::McpVerticalSpeed, "number"),
        spec(var::McpVnav, "number"),
        spec(var::McpLevelChange, "number"),
        spec(var::McpHeadingSelect, "number"),
        spec(var::McpVerticalSpeedButton, "number"),
        spec(var::McpApproach, "number"),
        spec(var::McpVorLoc, "number"),
        spec(var::McpChangeover, "number"),
        spec(var::McpCommandA, "number"),
        spec(var::McpDisengage, "number"),
        spec(var::SelectedSpeed, "knots"),
        spec(var::SelectedMach, "mach"),
        spec(var::SelectedVerticalSpeed, "feet per minute"),
        spec(var::SpeedInMach, "number"),
        spec(var::EfisMinimumsReset2, "number"),
        spec(var::VorAdf1Captain, "number"),
        spec(var::VorAdf2Captain, "number"),
        spec(var::VorAdf1FirstOfficer, "number"),
        spec(var::VorAdf2FirstOfficer, "number"),
        spec(var::FuelPumpForward1, "number"),
        spec(var::FuelPumpAft1, "number"),
        spec(var::FuelPumpForward2, "number"),
        spec(var::FuelPumpAft2, "number"),
        spec(var::FuelPumpCenterLeft, "number"),
        spec(var::FuelPumpCenterRight, "number"),
        spec(var::Recall2, "number"),
        spec(var::PassengerAttend, "number"),
        spec(var::WeatherRadarTest, "number"),
        spec(var::RecircFan1, "number"),
        spec(var::RecircFan2, "number"),
        spec(var::LeftPack, "number"),
        spec(var::RightPack, "number"),
        spec(var::IsolationValve, "number"),
        spec(var::EngineBleed1, "number"),
        spec(var::EngineBleed2, "number"),
        spec(var::ApuBleed, "number"),
        spec(var::Generator1, "number"),
        spec(var::Generator2, "number"),
        spec(var::ApuGenerator1, "number"),
        spec(var::ApuGenerator2, "number"),
        spec(var::FuelCenterQuantity, "gallons"),
        spec(var::SeatBelts, "bool"),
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
    for (const auto door : var::DoorOpen) {
        list.push_back(spec(door, "percent over 100"));
    }
    // load sheet (shared by every aircraft)
    const auto loadSheet = app::crew::loadSheetVariables();
    list.insert(list.end(), loadSheet.begin(), loadSheet.end());
    return list;
}

std::unique_ptr<domain::Sop> B38mModule::createSop() const {
    return std::make_unique<B38mSop>();
}

std::vector<app::TestAction> B38mModule::testActions() const {
    return {
        {"landingLightsOn", "Landing lights ON", flat(controls::landingLights(true))},
        {"landingLightsOff", "Landing lights OFF", flat(controls::landingLights(false))},
        {"positionStrobe", "Position lights STROBE & STEADY", flat(controls::positionLight(positionLight::StrobeAndSteady))},
        {"positionSteady", "Position lights STEADY", flat(controls::positionLight(positionLight::Steady))},
        {"positionOff", "Position lights OFF", flat(controls::positionLight(positionLight::Off))},
        {"taxiLightOn", "Taxi light ON", flat(controls::taxiLight(true))},
        {"taxiLightOff", "Taxi light OFF", flat(controls::taxiLight(false))},
        {"runwayTurnoffOn", "Runway turnoff lights ON", flat(controls::runwayTurnoffLights(true))},
        {"runwayTurnoffOff", "Runway turnoff lights OFF", flat(controls::runwayTurnoffLights(false))},
        {"wingLightsOn", "Wing lights ON", flat(controls::wingLights(true))},
        {"wingLightsOff", "Wing lights OFF", flat(controls::wingLights(false))},
        {"wheelWellOn", "Wheel well lights ON", flat(controls::wheelWellLights(true))},
        {"wheelWellOff", "Wheel well lights OFF", flat(controls::wheelWellLights(false))},
        {"windowHeatOn", "Window heat ON", flat(controls::windowHeat(true))},
        {"windowHeatOff", "Window heat OFF", flat(controls::windowHeat(false))},
        {"elecHydOn", "Electric hydraulic pumps ON", flat(controls::electricHydraulicPumps(true))},
        {"elecHydOff", "Electric hydraulic pumps OFF", flat(controls::electricHydraulicPumps(false))},
        {"engHydOn", "Engine hydraulic pumps ON", flat(controls::engineHydraulicPumps(true))},
        {"engHydOff", "Engine hydraulic pumps OFF", flat(controls::engineHydraulicPumps(false))},
        {"batteryOn", "Battery ON (guard closed)", flat(controls::battery(true))},
        {"groundPowerOn", "Ground power ON", flat(controls::groundPowerOn())},
        {"cabUtilOn", "CAB/UTIL and IFE/PASS SEATS ON", flat(controls::cabinPower(true))},
        {"cabUtilOff", "CAB/UTIL and IFE/PASS SEATS OFF", flat(controls::cabinPower(false))},
        {"startSwitchesOff", "Engine start switches OFF", flat(controls::engineStartSwitches(ignition::Off))},
        {"startSwitchesCont", "Engine start switches CONT", flat(controls::engineStartSwitches(ignition::Continuous))},
        {"antiIceEngWing", "Engine and wing anti-ice ON", flat(controls::antiIce(antiIce::EngineAndWing))},
        {"antiIceOff", "Engine and wing anti-ice OFF", flat(controls::antiIce(antiIce::Off))},
        {"fireTestPush", "Fire detection test OVHT/FIRE (press)", flat(controls::selector(var::FireDetectionTest, test::FireOverheatFire))},
        {"fireTestRelease", "Fire detection test (release)", flat(controls::selector(var::FireDetectionTest, test::FireNeutral))},
        {"stallTestPush", "Stall warning test 1 (press)", flat(controls::selector(var::StallWarningTest1, test::Pushed))},
        {"stallTestRelease", "Stall warning test 1 (release)", flat(controls::selector(var::StallWarningTest1, test::Released))},
        {"lightsTest", "Master lights TEST", flat(controls::selector(var::MasterLights, test::LightsTest))},
        {"lightsBright", "Master lights BRT", flat(controls::selector(var::MasterLights, test::LightsBright))},
        {"irsNav", "IRS NAV", flat(controls::irs(irs::Nav))},
        {"irsOff", "IRS OFF", flat(controls::irs(irs::Off))},
        {"pressurization", "Pressurization FLT ALT 35000, LAND ALT 0", flat(controls::pressurization(35000, 0))},
        {"autobrakeRto", "Autobrake RTO", flat(controls::autobrake(autobrake::Rto))},
        {"autobrakeTwo", "Autobrake 2", flat(controls::autobrake(autobrake::Two))},
        {"fmcLegs", "CDU (first officer) LEGS", controls::fmcLegsPage(domain::Seat::FirstOfficer)},
        {"probeHeatOn", "Probe heat ON", flat(controls::probeHeat(true))},
        {"probeHeatOff", "Probe heat OFF", flat(controls::probeHeat(false))},
        {"flapsFive", "Flaps 5", flat(controls::flaps(flaps::Five))},
        {"flapsUp", "Flaps UP", flat(controls::flaps(flaps::Up))},
        {"speedbrakeArm", "Speedbrake ARM", flat(controls::speedbrakeArm(true))},
        {"speedbrakeDisarm", "Speedbrake DOWN", flat(controls::speedbrakeArm(false))},
        {"transponderOn", "Transponder ON (XPNDR)", flat(controls::transponderOn())},
        {"transponderStby", "Transponder STBY", flat(controls::transponderStandby())},
        {"tcasTaRa", "TCAS TA/RA", flat(controls::tcas(true))},
        {"tcasOff", "TCAS off (XPNDR)", flat(controls::tcas(false))},
        // the flows hold START for 3 s: the spring-loaded switch returns to ON in the simulator, one action set
        // cannot hold it
        {"apuStart", "APU START", flat(controls::apuStart())},
        {"apuOff", "APU OFF", flat(controls::apuOff())},
        {"exitLightsArmed", "Emergency exit lights ARMED (guard closed)", flat(controls::emergencyExitLights(exitLights::Armed))},
        {"exitLightsOff", "Emergency exit lights OFF (guard open)", flat(controls::emergencyExitLights(exitLights::Off))},
        {"mcpAltitude", "MCP altitude 5000", controls::mcpAltitude(5000)},
        {"headingBug", "Heading bug 270", controls::headingBug(270)},
        {"altimeters", "Altimeters 1013 hPa", flat(controls::altimeters(1013.0))},
        {"packsAuto", "Packs AUTO", flat(controls::packs(pack::Auto))},
        {"packsOff", "Packs OFF", flat(controls::packs(pack::Off))},
    };
}

std::vector<app::BriefingField> B38mModule::briefingFields(domain::BriefingKind kind,
                                                           const domain::VariableReader& aircraft) const {
    return b38m::briefingFields(kind, aircraft);
}

bool B38mModule::gearSelectedUp(const domain::VariableReader& aircraft) const {
    return aircraft.read(var::GearHandleDown) == 0.0;  // unknown (NaN) is not up
}

domain::AutoflightPlan B38mModule::planAutoflight(const domain::AutoflightOrder& order,
                                                  const domain::VariableReader& aircraft, bool correction) const {
    return b38m::planAutoflight(order, aircraft, correction);
}

domain::BriefingValues B38mModule::parseSpokenBriefing(domain::BriefingKind kind, std::string_view transcript,
                                                       std::string_view language) const {
    if (language == "es") {
        return b38m::parseSpokenBriefingEs(kind, transcript);
    }
    return b38m::parseSpokenBriefing(kind, transcript);
}

}  // namespace vc::b38m
