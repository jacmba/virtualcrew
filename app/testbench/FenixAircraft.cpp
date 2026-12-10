#include "FenixAircraft.h"

#include <string>

#include "SimulatedAircraft.h"
#include "aircraft/a32x/A32xVariables.h"
#include "application/crew/CrewVariables.h"

namespace vc::testbench {

void initializeParkedFenix(SimulatedAircraft& simulator) {
    namespace var = a32x::var;
    const auto set = [&simulator](std::string_view name, double value) { simulator.setValue(std::string(name), value); };

    set(var::AircraftType, 3.0);  // A320: the Fenix has finished loading
    // cold and dark: batteries, ADIRS, APU, lights and signs off
    for (const auto name : {var::Battery1, var::Battery2, var::Irs1, var::Irs2, var::Irs3, var::ApuMaster, var::ApuBleed,
                            var::Strobe, var::Beacon, var::WingLights, var::RunwayTurnoff, var::NoseLight, var::NavLogo,
                            var::Signs, var::DomeLight, var::TcasMode, var::EngineMaster1, var::EngineMaster2}) {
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
    set(var::PredictiveWindshear, a32x::position::On);
    set(var::ParkingBrake, 1.0);
    set(var::GearLever, 1.0);
    set(var::GearPosition, 1.0);
    set(var::Flaps, a32x::flaps::Up);
    set(var::Speedbrake, 1.0);  // retracted
    set(var::ThrottleLeft, 2.0);
    set(var::ThrottleRight, 2.0);
    // the press counters and the lamps start at 0
    for (const auto name : {var::EcamTo, var::ApuStart, var::Ap1, var::FlightDirector1, var::FlightDirector2}) {
        set(name, 0.0);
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
    set(var::Qnh, 1013.0);
    set(var::ElevatorPosition, 0.0);
    set(var::AileronPosition, 0.0);
    set(var::RudderPosition, 0.0);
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
