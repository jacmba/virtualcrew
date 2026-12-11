#include "SimulatedAircraft.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/b38m/B38mVariables.h"

namespace vc::testbench {

namespace {

constexpr const char* GEAR_HANDLE = "A:GEAR HANDLE POSITION";
constexpr const char* FLAPS_INDEX = "A:FLAPS HANDLE INDEX";
constexpr int FLAPS_POSITIONS = 8;
constexpr double FLAPS_SET_MAX = 16383.0;
constexpr const char* DOOR_OPEN_PREFIX = "A:INTERACTIVE POINT OPEN:";
constexpr int DOOR_POINTS = 12;

QString describe(const domain::CockpitAction& action) {
    using Kind = domain::CockpitAction::Kind;
    const QString name = QString::fromStdString(action.name);
    switch (action.kind) {
        case Kind::SetVariable: return QStringLiteral("SET %1 = %2").arg(name).arg(action.value);
        case Kind::StepVariable: return QStringLiteral("STEP %1 += %2").arg(name).arg(action.value);
        case Kind::InputEvent: return QStringLiteral("INPUT B:%1 = %2").arg(name).arg(action.value);
        case Kind::KeyEvent: break;
    }
    QString text = QStringLiteral("KEY %1").arg(name);
    if (action.value != 0.0 || action.value2 != 0.0) {
        text += QStringLiteral(" (%1, %2)").arg(action.value).arg(action.value2);
    }
    return text;
}

}  // namespace

SimulatedAircraft::SimulatedAircraft(QObject* parent) : QObject(parent) {
    // parked at a gate before boarding is over: the main door is open and the jetway is attached
    setValue(std::string(DOOR_OPEN_PREFIX) + "0", 1.0);
    setValue(JETWAY_ATTACHED, 1.0);
}

const std::vector<AircraftPreset>& SimulatedAircraft::presets() {
    static const std::vector<AircraftPreset> list = {
        {QStringLiteral("Boeing 737 MAX 8"), app::AircraftIdentity{"B38M", "Boeing 737 MAX 8", "Boeing 737 MAX 8"}},
        {QStringLiteral("Airbus A320neo"), app::AircraftIdentity{"A20N", "Airbus A320neo", "Airbus A320neo"}},
        {QStringLiteral("None (menus)"), std::nullopt},
        {QStringLiteral("Fenix A320 (A32X)"),
         app::AircraftIdentity{"ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text", "FenixA320 CFM SL"}},
    };
    return list;
}

void SimulatedAircraft::setConnectionState(app::ConnectionState state) {
    if (connection_ != state) {
        connection_ = state;
        emit connectionChanged();
    }
}

void SimulatedAircraft::setPreset(int index) {
    if (index < 0 || index >= static_cast<int>(presets().size()) || index == presetIndex_) {
        return;
    }
    presetIndex_ = index;
    emit aircraftChanged();
}

void SimulatedAircraft::setSimulationRunning(bool running) {
    if (running_ != running) {
        running_ = running;
        emit runningChanged();
    }
}

void SimulatedAircraft::setValue(const std::string& name, double value) {
    const double old = snapshot_.read(name);
    if (!std::isnan(old) && old == value) {
        return;
    }
    snapshot_.set(name, value);
    emit valueChanged(QString::fromStdString(name), value);
}

void SimulatedAircraft::injectRequest(app::SimulatorRequest request) {
    requests_.push_back(request);
}

std::optional<app::AircraftIdentity> SimulatedAircraft::aircraft() const {
    if (connection_ != app::ConnectionState::Connected) {
        return std::nullopt;
    }
    return presets()[static_cast<std::size_t>(presetIndex_)].identity;
}

void SimulatedAircraft::subscribe(const std::vector<app::VariableSpec>& variables) {
    subscribed_ = variables;
    for (const auto& spec : variables) {
        if (std::isnan(snapshot_.read(spec.name))) {
            setValue(spec.name, 0.0);  // a plausible parked aircraft rather than NaN
        }
    }
    emit subscriptionChanged();
}

void SimulatedAircraft::probeSubscribe(const std::vector<app::VariableSpec>& variables) {
    probeView_.locals.clear();
    for (const auto& spec : variables) {
        if (spec.name.starts_with("L:")) {
            probeView_.locals.insert(spec.name);
        }
    }
}

double SimulatedAircraft::ProbeView::read(std::string_view name) const {
    const double value = snapshot_.read(name);
    if (std::isnan(value) && locals.contains(name)) {
        return 0.0;
    }
    return value;
}

void SimulatedAircraft::execute(const domain::CockpitActions& actions) {
    if (actionObserver_ && !actions.empty()) {
        actionObserver_(actions);
    }
    for (const auto& action : actions) {
        executed_.push_back(action);
        if (executed_.size() > MAX_LOGGED) {
            executed_.erase(executed_.begin());
        }
        emit actionExecuted(describe(action));
        apply(action);
    }
}

void SimulatedAircraft::bindButtons(const app::ButtonBinding& primary, const app::ButtonBinding& secondary) {
    primary_ = primary;
    secondary_ = secondary;
}

std::vector<app::SimulatorRequest> SimulatedAircraft::takeRequests() {
    return std::exchange(requests_, {});
}

void SimulatedAircraft::apply(const domain::CockpitAction& action) {
    using Kind = domain::CockpitAction::Kind;
    switch (action.kind) {
        case Kind::SetVariable:
            setValue(action.name, action.value);
            applyFenixVariable(action);
            break;
        case Kind::StepVariable: {
            const double current = value(action.name);
            setValue(action.name, (std::isnan(current) ? 0.0 : current) + action.value);
            applyFenixVariable(action);
            break;
        }
        case Kind::InputEvent:
            // every input event keeps its value (stable switches, e.g. the weather radar TEST/NORM switch); the
            // spring-loaded ones are sent repeatedly by the crew and set back to neutral at the end of the hold
            setValue("B:" + action.name, action.value);
            // the speedbrake lever of the Asobo 737 arms the spoilers at 30
            if (action.name == "HANDLING_SPEED_BRAKES") {
                setValue("A:SPOILERS ARMED", std::abs(action.value - 0.30) < 0.01 ? 1.0 : 0.0);
            }
            // the MCP altitude input event shows in the selected altitude of the Asobo 737
            if (action.name == "FCC_ALTITUDE_SEL") {
                setValue("A:AUTOPILOT ALTITUDE LOCK VAR:3", action.value);
            }
            applyMcpEvent(action);
            break;
        case Kind::KeyEvent: applyKeyEvent(action); break;
    }
}

void SimulatedAircraft::applyMcpEvent(const domain::CockpitAction& action) {
    namespace var = b38m::var;
    const bool inMach = value(std::string(var::SpeedInMach)) > 0.5;
    if (action.name == "FCC_SPEED_SEL") {
        // knots, or the Mach number times 100 when the display is in Mach
        if (inMach) {
            setValue(std::string(var::SelectedMach), action.value / 100.0);
        } else {
            setValue(std::string(var::SelectedSpeed), action.value);
        }
    } else if (action.name == "FCC_VERTICAL_SPEED_SEL") {
        setValue(std::string(var::SelectedVerticalSpeed), action.value);
    } else if (action.name == "FCC_HEADING_SEL") {
        setValue(std::string(var::HeadingBug), action.value);
    } else if (action.name == "FCC_CHANGEOVER" && action.value > 0.5) {
        setValue(std::string(var::SpeedInMach), inMach ? 0.0 : 1.0);
    }
}

void SimulatedAircraft::applyFenixVariable(const domain::CockpitAction& action) {
    namespace var = a32x::var;
    if (!action.name.starts_with("L:")) {
        return;
    }
    if (applyFcu(action)) {
        return;
    }
    if (action.name == var::GearLever) {
        // the gear follows its lever (at once: the simulation has no gear travel time)
        setValue(std::string(var::GearPosition), action.value > 0.5 ? 1.0 : 0.0);
        return;
    }
    // EXT PWR pushbutton: with the ground power connected (AVAIL lamp) a press supplies the aircraft (ON lamp on, AVAIL
    // lamp out); pressing the ON button again disconnects it. A press with the ground power not available does nothing
    if (action.name == var::ExtPwr) {
        const bool on = value(std::string(var::ExtPwrOn)) > 0.5;
        const bool available = value(std::string(var::ExtPwrAvail)) > 0.5;
        if (on) {
            setValue(std::string(var::ExtPwrOn), 0.0);
            setValue(std::string(var::ExtPwrAvail), 1.0);
        } else if (available) {
            setValue(std::string(var::ExtPwrOn), 1.0);
            setValue(std::string(var::ExtPwrAvail), 0.0);
        }
        return;
    }
    // the MIP pushbuttons are clicked: each click adds 2 to their counter (press and release, as the real Fenix), the button
    // acts when the counter becomes odd (the press)
    const bool pressed = action.kind == domain::CockpitAction::Kind::StepVariable &&
                         std::lround(value(action.name)) % 2 != 0;
    // GPWS TERRAIN ON ND of the first officer: toggles its lamp
    if (action.name == var::TerrainOnNdFo) {
        if (pressed) {
            setValue(std::string(var::TerrainOnNdFoLamp), value(std::string(var::TerrainOnNdFoLamp)) > 0.5 ? 0.0 : 1.0);
        }
        return;
    }
    // EFIS baro STD pushbuttons: the counter goes up with the pull (STD) and down with the push (QNH)
    for (const auto& [counter, lamp] : {std::pair{var::Efis1BaroStd, var::Efis1Qnh}, std::pair{var::Efis2BaroStd, var::Efis2Qnh}}) {
        if (action.name == counter && action.kind == domain::CockpitAction::Kind::StepVariable) {
            setValue(std::string(lamp), action.value > 0.0 ? 0.0 : 1.0);
            return;
        }
    }
    // EFIS pushbuttons (FD, LS, CSTR...): each press toggles the lamp of the button
    for (const auto& buttons : {std::span<const var::EfisButton>(var::FlightDirectors),
                                std::span<const var::EfisButton>(var::LocalizerScales),
                                std::span<const var::EfisButton>(var::EfisOptions)}) {
        for (const auto& entry : buttons) {
            if (action.name == entry.button) {
                if (pressed) {
                    setValue(std::string(entry.lamp), value(std::string(entry.lamp)) > 0.5 ? 0.0 : 1.0);
                }
                return;
            }
        }
    }
    // autobrake pushbuttons: pressing one lights its lamp and puts the others out, pressing the lit one again disarms it
    for (std::size_t i = 0; i < std::size(var::Autobrake); ++i) {
        if (action.name == var::Autobrake[i] && pressed) {
            const bool wasLit = value(std::string(var::AutobrakeLamp[i])) > 0.5;
            for (std::size_t other = 0; other < std::size(var::AutobrakeLamp); ++other) {
                setValue(std::string(var::AutobrakeLamp[other]), other == i && !wasLit ? 1.0 : 0.0);
            }
        }
    }
}

bool SimulatedAircraft::applyFcu(const domain::CockpitAction& action) {
    namespace var = a32x::var;
    const std::string& name = action.name;
    const bool step = action.kind == domain::CockpitAction::Kind::StepVariable;
    const auto add = [this](std::string_view variable, double delta, double wrap) {
        double next = value(std::string(variable));
        next = (std::isnan(next) ? 0.0 : next) + delta;
        if (wrap > 0.0) {
            next = std::fmod(std::fmod(next, wrap) + wrap, wrap);
        }
        setValue(std::string(variable), next);
    };
    // the knobs: the counters go up with the pull and down with the push, the windows follow
    const auto knob = [&](std::string_view managed) { setValue(std::string(managed), action.value > 0.0 ? 0.0 : 1.0); };
    const auto lamp = [&](std::string_view lampName) {
        setValue(std::string(lampName), value(std::string(lampName)) > 0.5 ? 0.0 : 1.0);
    };
    if (name == var::EncoderHeading && step) {
        add(var::FcuHeading, action.value, 360.0);
    } else if (name == var::EncoderSpeed && step) {
        const bool mach = value(std::string(var::MachMode)) > 0.5;
        add(var::FcuSpeed, mach ? action.value / 100.0 : action.value, 0.0);
    } else if (name == var::EncoderAltitude && step) {
        add(var::FcuAltitude, action.value * (value(std::string(var::AltitudeScale)) > 0.5 ? 1000.0 : 100.0), 0.0);
    } else if (name == var::EncoderVerticalSpeed && step) {
        add(var::FcuVerticalSpeed, action.value * 100.0, 0.0);
    } else if (name == var::KnobHeading && step) {
        knob(var::HeadingManaged);
    } else if (name == var::KnobSpeed && step) {
        knob(var::SpeedManaged);
    } else if (name == var::KnobAltitude && step) {
        knob(var::AltitudeManaged);
    } else if (name == var::KnobVerticalSpeed && step) {
        setValue(std::string(var::VerticalSpeedDashed), action.value > 0.0 ? 0.0 : 1.0);
    } else if (name == var::Ap1 && step) {
        lamp(var::LampAp1);
    } else if (name == var::Ap2 && step) {
        lamp(var::LampAp2);
    } else if (name == var::Athr && step) {
        lamp(var::LampAthr);
    } else if (name == var::SpeedMach && step) {
        const bool mach = value(std::string(var::MachMode)) > 0.5;
        setValue(std::string(var::MachMode), mach ? 0.0 : 1.0);
        setValue(std::string(var::FcuSpeed), mach ? 250.0 : 0.78);
    } else {
        return false;
    }
    return true;
}

void SimulatedAircraft::applyKeyEvent(const domain::CockpitAction& action) {
    const std::string& name = action.name;
    const int flaps = static_cast<int>(std::lround(value(FLAPS_INDEX)));
    if (name == "GEAR_UP") {
        setValue(GEAR_HANDLE, 0.0);
    } else if (name == "GEAR_DOWN") {
        setValue(GEAR_HANDLE, 1.0);
    } else if (name == "GEAR_TOGGLE") {
        setValue(GEAR_HANDLE, value(GEAR_HANDLE) >= 0.5 ? 0.0 : 1.0);
    } else if (name == "FLAPS_UP") {
        setFlaps(0);
    } else if (name == "FLAPS_DOWN") {
        setFlaps(FLAPS_POSITIONS);
    } else if (name == "FLAPS_INCR") {
        setFlaps(flaps + 1);
    } else if (name == "FLAPS_DECR") {
        setFlaps(flaps - 1);
    } else if (name == "FLAPS_SET") {
        setFlaps(static_cast<int>(std::lround(action.value / FLAPS_SET_MAX * FLAPS_POSITIONS)));
    } else if (name == "CLOSE_AIRCRAFT_DOORS") {
        // value: door index + 1, 0 for all of them
        const int door = static_cast<int>(std::lround(action.value));
        for (int i = 0; i < DOOR_POINTS; ++i) {
            if (door == 0 || door == i + 1) {
                setValue(DOOR_OPEN_PREFIX + std::to_string(i), 0.0);
            }
        }
    } else if (name == "TOGGLE_JETWAY") {
        setValue(JETWAY_ATTACHED, value(JETWAY_ATTACHED) >= 0.5 ? 0.0 : 1.0);
    } else if (name == "TOGGLE_RAMPTRUCK") {
        setValue(STAIRS_ATTACHED, value(STAIRS_ATTACHED) >= 0.5 ? 0.0 : 1.0);
    } else if (name == "HEADING_BUG_SET") {
        setValue("A:AUTOPILOT HEADING LOCK DIR", action.value);
    } else if (name == "KOHLSMAN_SET") {
        // millibars * 16 for the altimeter given (1 captain, 2 first officer)
        setValue(action.value2 == 2.0 ? "A:KOHLSMAN SETTING MB:2" : "A:KOHLSMAN SETTING MB:1", action.value / 16.0);
    } else if (name == "SPOILERS_ARM_ON" || name == "SPOILERS_ARM_OFF") {
        setValue("A:SPOILERS ARMED", name == "SPOILERS_ARM_ON" ? 1.0 : 0.0);
    } else if (name == "LANDING_LIGHTS_SET") {
        setValue("A:LIGHT LANDING", action.value);
    } else if (name == "STROBES_SET") {
        setValue("A:LIGHT STROBE", action.value);
    } else if (name == "TAXI_LIGHTS_SET") {
        setValue("A:LIGHT TAXI", action.value);
    } else if (name == "BEACON_LIGHTS_SET") {
        setValue("A:LIGHT BEACON", action.value);
    } else if (name == "PITOT_HEAT_SET") {
        setValue("A:PITOT HEAT", action.value);
    }
}

void SimulatedAircraft::setFlaps(int index) {
    setValue(FLAPS_INDEX, std::clamp(index, 0, FLAPS_POSITIONS));
}

}  // namespace vc::testbench
