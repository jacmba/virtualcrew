#include "A32xModule.h"

#include <algorithm>
#include <cctype>
#include <span>

#include "A32xAutoflight.h"
#include "A32xControls.h"
#include "A32xSop.h"
#include "A32xVariables.h"
#include "application/crew/CrewVariables.h"
#include "briefing/A32xBriefing.h"
#include "briefing/A32xSpokenBriefing.h"
#include "briefing/A32xSpokenBriefingEs.h"

namespace vc::a32x {

namespace {

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

domain::CockpitActions flat(const domain::Gestures& gestures) {
    return domain::flatten(gestures);
}

app::VariableSpec spec(std::string_view name, const char* unit) {
    return {std::string(name), unit};
}

}  // namespace

bool A32xModule::matches(const app::AircraftIdentity& aircraft) const {
    const std::string title = upper(aircraft.title);
    if (title.find("FENIX") == std::string::npos) {
        return false;
    }
    return title.find("A319") != std::string::npos || title.find("A320") != std::string::npos ||
           title.find("A321") != std::string::npos;
}

std::vector<app::VariableSpec> A32xModule::variables() const {
    std::vector<app::VariableSpec> list = {
        spec(var::OnGround, "bool"),
        spec(var::IndicatedAirspeed, "knots"),
        spec(var::GroundSpeed, "knots"),
        spec(var::VerticalSpeed, "feet per minute"),
        spec(var::RadioAltitude, "feet"),
        spec(var::IndicatedAltitude, "feet"),
        spec(var::PressureAltitude, "feet"),
        spec(var::GearPosition, "percent over 100"),
        spec(var::Pitch, "degrees"),
        spec(var::Bank, "degrees"),
        spec(var::TotalWeight, "kilograms"),
        spec(var::Engine1N1, "percent"),
        spec(var::Engine2N1, "percent"),
        spec(var::Engine1N2, "percent"),
        spec(var::Engine2N2, "percent"),
        spec(var::Engine1Combustion, "bool"),
        spec(var::Engine2Combustion, "bool"),
        spec(var::Qnh, "millibars"),
        spec(var::FuelQuantity, "kilograms"),
        spec(var::SpoilersLeft, "percent"),
        spec(var::Reverser1, "percent"),
        spec(var::Reverser2, "percent"),
        spec(var::ElevatorPosition, "percent over 100"),
        spec(var::AileronPosition, "percent over 100"),
        spec(var::RudderPosition, "percent over 100"),
        spec(var::BrakeLeft, "percent over 100"),
        spec(var::BrakeRight, "percent over 100"),
        spec(var::BrakeLeftEx1, "percent over 100"),
        spec(var::BrakeRightEx1, "percent over 100"),
        spec(var::FenixBrakeLeft, "number"),
        spec(var::FenixBrakeRight, "number"),
        spec(var::SidestickPitch, "number"),
        spec(var::SidestickRoll, "number"),
        spec(var::FuelLeftMain, "gallons"),
        spec(var::FuelRightMain, "gallons"),
        spec(var::ApuAvail, "number"),
        spec(var::YellowElecPump, "number"),
        spec(var::WingAntiIce, "number"),
        spec(var::Engine1AntiIce, "number"),
        spec(var::Engine2AntiIce, "number"),
        spec(var::AircraftType, "number"),
        spec(var::Strobe, "number"),
        spec(var::Beacon, "number"),
        spec(var::WingLights, "number"),
        spec(var::RunwayTurnoff, "number"),
        spec(var::LandingLeft, "number"),
        spec(var::LandingRight, "number"),
        spec(var::NoseLight, "number"),
        spec(var::NavLogo, "number"),
        spec(var::Signs, "number"),
        spec(var::SignsSmoking, "number"),
        spec(var::DomeLight, "number"),
        spec(var::Irs1, "number"),
        spec(var::Irs2, "number"),
        spec(var::Irs3, "number"),
        spec(var::EngineMode, "number"),
        spec(var::EngineMaster1, "number"),
        spec(var::EngineMaster2, "number"),
        spec(var::Battery1, "number"),
        spec(var::Battery2, "number"),
        spec(var::ApuMaster, "number"),
        spec(var::ApuBleed, "number"),
        spec(var::TcasMode, "number"),
        spec(var::PredictiveWindshear, "number"),
        spec(var::WeatherRadarSys, "number"),
        spec(var::WeatherRadarMultiscan, "number"),
        spec(var::WeatherRadarGcs, "number"),
        spec(var::XpdrOperation, "number"),
        spec(var::XpdrAltReporting, "number"),
        spec(var::TimeOfDay, "enum"),
        spec(var::TerrainOnNdFo, "number"),
        spec(var::TerrainOnNdFoLamp, "number"),
        spec(var::Efis1BaroStd, "number"),
        spec(var::Efis2BaroStd, "number"),
        spec(var::Efis1Qnh, "number"),
        spec(var::Efis2Qnh, "number"),
        spec(var::Efis1BaroHpa, "number"),
        spec(var::Efis2BaroHpa, "number"),
        spec(var::Efis1BaroMode, "number"),
        spec(var::Efis1BaroInch, "number"),
        spec(var::GearLever, "number"),
        spec(var::Pack1, "number"),
        spec(var::Pack2, "number"),
        spec(var::ParkingBrake, "number"),
        spec(var::Flaps, "number"),
        spec(var::Speedbrake, "number"),
        spec(var::ThrottleLeft, "number"),
        spec(var::ThrottleRight, "number"),
        // press counters: subscribed so that a press can write the counter + 1
        spec(var::EcamTo, "number"),
        spec(var::CallsAll, "number"),
        spec(var::ApuStart, "number"),
        spec(var::ExtPwr, "number"),
        spec(var::ExtPwrAvail, "number"),
        spec(var::ExtPwrOn, "number"),
        spec(var::Ap1, "number"),
        spec(var::FlightDirector1, "number"),
        spec(var::FlightDirector2, "number"),
        spec(var::MasterWarningCapt, "number"),
        spec(var::MasterCautionCapt, "number"),
        spec(var::MasterWarningFo, "number"),
        spec(var::MasterCautionFo, "number"),
        spec(var::FcuAltitude, "number"),
        // the FCU of the orders by voice: counters are subscribed so that a step can write the counter + n
        spec(var::EncoderSpeed, "number"),
        spec(var::EncoderHeading, "number"),
        spec(var::EncoderAltitude, "number"),
        spec(var::EncoderVerticalSpeed, "number"),
        spec(var::KnobSpeed, "number"),
        spec(var::KnobHeading, "number"),
        spec(var::KnobAltitude, "number"),
        spec(var::KnobVerticalSpeed, "number"),
        spec(var::AltitudeScale, "number"),
        spec(var::Ap2, "number"),
        spec(var::Athr, "number"),
        spec(var::Loc, "number"),
        spec(var::Appr, "number"),
        spec(var::Exped, "number"),
        spec(var::SpeedMach, "number"),
        spec(var::FcuSpeed, "number"),
        spec(var::FcuHeading, "number"),
        spec(var::FcuVerticalSpeed, "number"),
        spec(var::LampAp1, "number"),
        spec(var::LampAp2, "number"),
        spec(var::LampAthr, "number"),
        spec(var::SpeedManaged, "number"),
        spec(var::HeadingManaged, "number"),
        spec(var::AltitudeManaged, "number"),
        spec(var::MachMode, "number"),
        spec(var::VerticalSpeedDashed, "number"),
        spec(var::Heading, "degrees"),
        spec(var::Mach, "mach"),
        spec(var::PerfV1, "number"),
        spec(var::PerfVr, "number"),
        spec(var::PerfV2, "number"),
    };
    for (const auto pump : var::FuelPumps) {
        list.push_back(spec(pump, "number"));
    }
    for (const auto brake : var::Autobrake) {
        list.push_back(spec(brake, "number"));
    }
    for (const auto lamp : var::AutobrakeLamp) {
        list.push_back(spec(lamp, "number"));
    }
    // the EFIS control panels (after landing flow): the counters and the lamps of the buttons, the ADF/VOR selectors
    for (const auto& buttons : {std::span<const var::EfisButton>(var::FlightDirectors),
                                std::span<const var::EfisButton>(var::LocalizerScales),
                                std::span<const var::EfisButton>(var::EfisOptions)}) {
        for (const auto& entry : buttons) {
            list.push_back(spec(entry.button, "number"));
            list.push_back(spec(entry.lamp, "number"));
        }
    }
    for (const auto selector : var::EfisNavSelectors) {
        list.push_back(spec(selector, "number"));
    }
    const auto loadSheet = app::crew::loadSheetVariables();
    list.insert(list.end(), loadSheet.begin(), loadSheet.end());
    return list;
}

std::unique_ptr<domain::Sop> A32xModule::createSop() const {
    return std::make_unique<A32xSop>(cabinPanel_);
}

std::vector<app::TestAction> A32xModule::testActions() const {
    return {
        {"beaconOn", "Beacon ON", flat(controls::beacon(true))},
        {"beaconOff", "Beacon OFF", flat(controls::beacon(false))},
        {"strobeOn", "Strobe ON", flat(controls::strobe(position::StrobeOn))},
        {"strobeAuto", "Strobe AUTO", flat(controls::strobe(position::StrobeAuto))},
        {"landingLightsOn", "Landing lights ON", flat(controls::landingLights(true))},
        {"landingLightsOff", "Landing lights OFF", flat(controls::landingLights(false))},
        {"noseTaxi", "Nose light TAXI", flat(controls::noseLight(position::NoseTaxi))},
        {"noseTakeoff", "Nose light T.O.", flat(controls::noseLight(position::NoseTakeoff))},
        {"irsNav", "IRS NAV", flat(controls::irsNav())},
        {"flapsOne", "Flaps 1", flat(controls::flaps(flaps::One))},
        {"flapsUp", "Flaps UP", flat(controls::flaps(flaps::Up))},
        {"spoilersArm", "Ground spoilers ARM", flat(controls::speedbrakeArm(true))},
        {"takeoffConfigTest", "T.O. CONFIG test (press)", flat(controls::takeoffConfigTest())},
    };
}

std::vector<app::BriefingField> A32xModule::briefingFields(domain::BriefingKind kind,
                                                           const domain::VariableReader& aircraft) const {
    return a32x::briefingFields(kind, aircraft);
}

bool A32xModule::gearSelectedUp(const domain::VariableReader& aircraft) const {
    return aircraft.read(var::GearLever) == 0.0;  // unknown (NaN) is not up
}

domain::AutoflightPlan A32xModule::planAutoflight(const domain::AutoflightOrder& order,
                                                  const domain::VariableReader& aircraft, bool correction) const {
    return a32x::planAutoflight(order, aircraft, correction);
}

domain::BriefingValues A32xModule::parseSpokenBriefing(domain::BriefingKind kind, std::string_view transcript,
                                                       std::string_view language) const {
    if (language == "es") {
        return a32x::parseSpokenBriefingEs(kind, transcript);
    }
    return a32x::parseSpokenBriefing(kind, transcript);
}

}  // namespace vc::a32x
