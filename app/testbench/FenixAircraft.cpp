#include "FenixAircraft.h"

#include <span>
#include <string>

#include "SimulatedAircraft.h"
#include "aircraft/a32x/A32xVariables.h"
#include "application/crew/CrewVariables.h"

namespace vc::testbench {

void SimulatedCabinPanel::setCabinReady(bool ready) {
    simulator_.setValue(CABIN_READY, ready ? 1.0 : 0.0);
}

void SimulatedCabinPanel::readVirtualPurser(ReadDone done) {
    done(std::vector<app::PurserSetting>{{"virtual_purser", simulator_.value(VIRTUAL_PURSER) != 0.0}});
}

void SimulatedCabinPanel::writeVirtualPurser(std::vector<app::PurserSetting> settings, WriteDone done) {
    done(writeVirtualPurserBlocking(settings, 0));
}

bool SimulatedCabinPanel::writeVirtualPurserBlocking(const std::vector<app::PurserSetting>& settings, int) {
    for (const auto& setting : settings) {
        simulator_.setValue(VIRTUAL_PURSER, setting.on ? 1.0 : 0.0);
    }
    return true;
}

void initializeParkedFenix(SimulatedAircraft& simulator, bool night) {
    namespace var = a32x::var;
    const auto set = [&simulator](std::string_view name, double value) { simulator.setValue(std::string(name), value); };

    set(var::AircraftType, 3.0);  // A320: the Fenix has finished loading
    // cold and dark: batteries, ADIRS, APU, lights and signs off
    for (const auto name : {var::Battery1, var::Battery2, var::Irs1, var::Irs2, var::Irs3, var::ApuMaster, var::ApuBleed,
                            var::Strobe, var::Beacon, var::WingLights, var::RunwayTurnoff, var::NoseLight, var::NavLogo,
                            var::Signs, var::SignsSmoking, var::DomeLight, var::TcasMode, var::EngineMaster1, var::EngineMaster2}) {
        set(name, 0.0);
    }
    for (const auto pump : var::FuelPumps) {
        set(pump, 0.0);
    }
    set(var::LandingLeft, a32x::position::LandingRetract);
    set(var::LandingRight, a32x::position::LandingRetract);
    set(var::EngineMode, a32x::position::EngineModeNormal);
    set(var::Pack1, a32x::position::On);
    set(var::Pack2, a32x::position::On);
    // weather radar off, the transponder in STBY with ALT RPTG off, the baros in QNH 1017 hPa (29.92 inHg unit: hPa)
    set(var::WeatherRadarSys, a32x::position::RadarOff);
    set(var::PredictiveWindshear, a32x::position::Off);
    set(var::WeatherRadarMultiscan, a32x::position::Off);
    set(var::WeatherRadarGcs, a32x::position::Off);
    set(var::XpdrOperation, a32x::position::XpdrStandby);
    set(var::XpdrAltReporting, a32x::position::Off);
    set(var::TerrainOnNdFo, 0.0);
    set(var::TerrainOnNdFoLamp, 0.0);
    set(var::Efis1BaroStd, 0.0);
    set(var::Efis2BaroStd, 0.0);
    set(var::Efis1Qnh, 1.0);
    set(var::Efis2Qnh, 1.0);
    set(var::Efis1BaroHpa, 1017.0);
    set(var::Efis2BaroHpa, 1017.0);
    set(var::Efis1BaroMode, 1.0);
    set(var::Efis1BaroInch, 30.03);
    set(var::TimeOfDay, night ? 3.0 : 1.0);
    set(SimulatedCabinPanel::CABIN_READY, 0.0);
    set(SimulatedCabinPanel::VIRTUAL_PURSER, 1.0);
    set(var::ParkingBrake, 1.0);
    set(var::GearLever, 1.0);
    set(var::GearPosition, 1.0);
    set(var::Flaps, a32x::flaps::Up);
    set(var::Speedbrake, 1.0);  // retracted
    set(var::ThrottleLeft, 2.0);
    set(var::ThrottleRight, 2.0);
    // the press counters and the lamps start at 0
    for (const auto name : {var::EcamTo, var::ApuStart, var::ExtPwr, var::Ap1, var::FlightDirector1, var::FlightDirector2}) {
        set(name, 0.0);
    }
    // the EFIS control panels: the buttons and their lamps off, the ADF/VOR selectors at OFF
    for (const auto& buttons : {std::span<const var::EfisButton>(var::LocalizerScales),
                                std::span<const var::EfisButton>(var::EfisOptions)}) {
        for (const auto& entry : buttons) {
            set(entry.button, 0.0);
            set(entry.lamp, 0.0);
        }
    }
    for (const auto& entry : var::FlightDirectors) {
        set(entry.lamp, 0.0);
    }
    for (const auto selector : var::EfisNavSelectors) {
        set(selector, a32x::position::EfisNavOff);
    }
    for (const auto name : var::Autobrake) {
        set(name, 0.0);
    }
    for (const auto name : var::AutobrakeLamp) {
        set(name, 0.0);
    }
    for (const auto name : {var::MasterWarningCapt, var::MasterCautionCapt, var::MasterWarningFo, var::MasterCautionFo}) {
        set(name, 0.0);
    }
    // the ground power unit is connected at the gate: the AVAIL lamp of the EXT PWR pushbutton is on, the ON lamp is off
    // the FCU: windows managed (dashed), the lamps out, the altitude scale at 100 ft
    set(var::FcuSpeed, 100.0);
    set(var::FcuHeading, 0.0);
    set(var::FcuVerticalSpeed, 0.0);
    set(var::SpeedManaged, 1.0);
    set(var::HeadingManaged, 1.0);
    set(var::AltitudeManaged, 1.0);
    set(var::MachMode, 0.0);
    set(var::VerticalSpeedDashed, 1.0);
    set(var::AltitudeScale, 0.0);
    for (const auto name : {var::LampAp1, var::LampAp2, var::LampAthr, var::Ap2, var::Athr, var::Loc, var::Appr, var::Exped,
                            var::SpeedMach, var::KnobSpeed, var::KnobHeading, var::KnobAltitude, var::KnobVerticalSpeed,
                            var::EncoderSpeed, var::EncoderHeading, var::EncoderAltitude, var::EncoderVerticalSpeed}) {
        set(name, 0.0);
    }
    set(var::ExtPwrAvail, 1.0);
    set(var::ExtPwrOn, 0.0);
    set(var::Qnh, 1013.0);
    set(var::ElevatorPosition, 0.0);
    set(var::AileronPosition, 0.0);
    set(var::RudderPosition, 0.0);
    // the brake pedals and the sidestick released, the APU not available, the yellow pump and the anti-ice off, the wing tanks
    // balanced (gallons, about 6800 kg)
    for (const auto name : {var::BrakeLeft, var::BrakeRight, var::FenixBrakeLeft, var::FenixBrakeRight, var::SidestickPitch,
                            var::SidestickRoll, var::ApuAvail, var::YellowElecPump, var::WingAntiIce, var::Engine1AntiIce,
                            var::Engine2AntiIce}) {
        set(name, 0.0);
    }
    set(var::FuelLeftMain, 1120.0);
    set(var::FuelRightMain, 1120.0);
    set(var::SpoilersLeft, 0.0);
    set(var::Reverser1, 0.0);
    set(var::Reverser2, 0.0);

    // load sheet: a loaded A320, 137 passengers in two sections and two holds
    namespace crew = app::crew::var;
    set(crew::FuelQuantity, 6800.0);
    set(crew::TotalWeight, 6800.0 + 42600.0 + 165.0 + 11508.0 + 2980.0);
    set(crew::EmptyWeight, 42600.0);
    set(crew::MaxGrossWeight, 78000.0);
    set(crew::CgPercent, 26.1);
    set(crew::PayloadStationCount, 6.0);
    const struct {
        const char* name;
        double kg;
    } stations[] = {{"PILOT", 80.0},         {"COPILOT", 85.0},       {"ECONOMY FWD", 4620.0},
                    {"ECONOMY AFT", 6888.0}, {"CARGO FWD", 1480.0},   {"CARGO AFT", 1500.0}};
    for (std::size_t i = 0; i < 6; ++i) {
        set(crew::PayloadStationWeight[i], stations[i].kg);
        simulator.setText(std::string(crew::PayloadStationName[i]), stations[i].name);
    }
    set(crew::ZuluYear, 2026.0);
    set(crew::ZuluMonth, 12.0);
    set(crew::ZuluDay, 9.0);
    set(crew::ZuluTime, 10.0 * 3600.0 + 45.0 * 60.0);
    simulator.setText(std::string(crew::AtcId), "EC-LAE");
    simulator.setText(std::string(crew::AtcAirline), "LAE");
    simulator.setText(std::string(crew::AtcFlightNumber), "1234");
}

}  // namespace vc::testbench
