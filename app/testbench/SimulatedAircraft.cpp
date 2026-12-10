#include "SimulatedAircraft.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "aircraft/a32x/A32xVariables.h"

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
            break;
        case Kind::KeyEvent: applyKeyEvent(action); break;
    }
}

void SimulatedAircraft::applyFenixVariable(const domain::CockpitAction& action) {
    namespace var = a32x::var;
    if (!action.name.starts_with("L:")) {
        return;
    }
    if (action.name == var::GearLever) {
        // the gear follows its lever (at once: the simulation has no gear travel time)
        setValue(std::string(var::GearPosition), action.value > 0.5 ? 1.0 : 0.0);
        return;
    }
    // autobrake pushbuttons: pressing one lights its lamp and puts the others out, pressing the lit one again disarms it
    for (std::size_t i = 0; i < std::size(var::Autobrake); ++i) {
        if (action.name == var::Autobrake[i]) {
            const bool wasLit = value(std::string(var::AutobrakeLamp[i])) > 0.5;
            for (std::size_t other = 0; other < std::size(var::AutobrakeLamp); ++other) {
                setValue(std::string(var::AutobrakeLamp[other]), other == i && !wasLit ? 1.0 : 0.0);
            }
        }
    }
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
