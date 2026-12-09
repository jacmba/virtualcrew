#pragma once

#include <optional>
#include <string>
#include <vector>

#include "application/Settings.h"
#include "domain/CockpitAction.h"
#include "domain/VariableReader.h"

namespace vc::app {

enum class ConnectionState { Disconnected, Connecting, Connected };

/** The loaded aircraft as identified by the simulator */
struct AircraftIdentity {
    /** "A:ATC MODEL", e.g. "B38M" (may be a localisation key such as "TT:ATCCOM.AC_MODEL_B38M.0.text") */
    std::string atcModel;
    /** "A:ATC TYPE" */
    std::string atcType;
    /** "A:TITLE" */
    std::string title;

    bool operator==(const AircraftIdentity&) const = default;
};

/** Unit of a text variable (e.g. "A:ATC ID"): read as a string, see domain::VariableReader::text */
inline constexpr const char* TEXT_UNIT = "string";

/** A variable the crew reads, e.g. {"A:INDICATED ALTITUDE", "feet"}, {"L:SOME_VAR", "number"}, {"B:SOME_EVENT", ""} */
struct VariableSpec {
    std::string name;
    std::string unit;

    bool operator==(const VariableSpec&) const = default;
};

/** A request of the user received through the simulator */
/** Requests from the simulator. SimulatorQuit: the simulator is closing (the application may close with it) */
enum class SimulatorRequest { PrimaryButton, SecondaryButton, ShowWindow, SimulatorQuit };

/**
 * The simulator (driven port). Implemented with SimConnect, and by a simulated aircraft in the testbench. All calls are
 * made from the thread of the session.
 */
class SimulatorPort {
public:
    virtual ~SimulatorPort() = default;

    /** Processes the pending messages of the simulator and (re)connects if needed; called at every tick */
    virtual void poll() = 0;

    [[nodiscard]] virtual ConnectionState connectionState() const = 0;

    /** The aircraft of the current flight, nullopt in the menus or when not connected */
    [[nodiscard]] virtual std::optional<AircraftIdentity> aircraft() const = 0;

    /** False while the simulation is paused or in the menus */
    [[nodiscard]] virtual bool simulationRunning() const = 0;

    /** Replaces the variables read at every tick */
    virtual void subscribe(const std::vector<VariableSpec>& variables) = 0;

    /** Latest values of the subscribed variables, keyed by VariableSpec::name. NaN until received. */
    [[nodiscard]] virtual const domain::VariableReader& variables() const = 0;

    virtual void execute(const domain::CockpitActions& actions) = 0;

    /**
     * Listens to the crew buttons bound to the simulator (kinds SimEvent and LocalVariable, others are ignored) and to
     * the toolbar panel (client event "VirtualCrew.SHOW")
     */
    virtual void bindButtons(const ButtonBinding& primary, const ButtonBinding& secondary) = 0;

    /**
     * Which of the given input event names ("B:" variables, with or without the prefix) are not in the aircraft's input
     * events. nullopt while the input events of the aircraft are not (completely) enumerated.
     */
    [[nodiscard]] virtual std::optional<std::vector<std::string>> missingInputEvents(
        const std::vector<std::string>& names) const = 0;

    /** Requests received from the simulator since the last call */
    virtual std::vector<SimulatorRequest> takeRequests() = 0;
};

}  // namespace vc::app
