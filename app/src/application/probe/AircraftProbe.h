#pragma once

#include <string>
#include <vector>

#include "application/ports/Clock.h"
#include "application/ports/DiagnosticLog.h"
#include "application/ports/ProbePort.h"
#include "application/ports/SimulatorPort.h"
#include "application/probe/ProbeChanges.h"

namespace vc::app {

/** How the write test sets a variable */
enum class ProbeWriteMode {
    /** Writes the value once */
    Set,
    /** Writes 1, waits PULSE_MS, writes 0 (momentary buttons); the value is ignored */
    Pulse,
    /** Reads the current value and writes current + value (counters, encoders) */
    Step,
};

/**
 * "Probe aircraft variables" diagnostic: reads a list of candidate variables of whatever aircraft is loaded, logs their
 * initial value and every change, and can write a variable through plain SimConnect to find out whether it moves the
 * aircraft. Everything goes to the application log and to a dedicated probe log, every line starting with "PROBE".
 * Needs no aircraft module. Driven by tick().
 */
class AircraftProbe {
public:
    /** Time between the two writes of a pulse */
    static constexpr domain::TimeMs PULSE_MS = 200;
    /** Time from the last write to the read back */
    static constexpr domain::TimeMs READ_BACK_MS = 1000;
    /** The variables without a value after this time are reported once */
    static constexpr domain::TimeMs NO_VALUE_MS = 5000;

    AircraftProbe(SimulatorPort& simulator, ProbePort& probe, ProbeLog& probeLog, DiagnosticLog& log, const Clock& clock)
        : simulator_(simulator), probe_(probe), probeLog_(probeLog), log_(log), clock_(clock) {}

    /** Starts probing `variables` (restarts if already probing); `source` names the candidate file for the log. False if there is nothing to probe. */
    bool start(const std::vector<VariableSpec>& variables, const std::string& source);
    void stop();
    [[nodiscard]] bool active() const { return active_; }
    /** Path of the dedicated log of the current or last probe */
    [[nodiscard]] const std::string& logPath() const { return logPath_; }
    [[nodiscard]] std::size_t variableCount() const { return variables_.size(); }

    /** Reads the variables, logs what changed and runs the pending writes; cheap when not probing */
    void tick();

    /**
     * Write test of an "L:" variable ("L:" is added if missing; "A:" simulation variables are accepted too). Returns an
     * error text, empty if the write was sent. Logged as "PROBE write L:X = v (mode)", the read back follows READ_BACK_MS later.
     */
    std::string writeTest(const std::string& variable, double value, ProbeWriteMode mode);

private:
    struct Pending {
        domain::TimeMs due = 0;
        enum class Kind { Write, ReadBack } kind = Kind::ReadBack;
        std::string name;
        double value = 0.0;
        std::string note;
    };

    void log(const std::string& line);
    void logAircraft();
    void runPending(domain::TimeMs now);
    void reportMissing();
    void write(const std::string& name, double value, const std::string& note);

    SimulatorPort& simulator_;
    ProbePort& probe_;
    ProbeLog& probeLog_;
    DiagnosticLog& log_;
    const Clock& clock_;

    bool active_ = false;
    std::string logPath_;
    std::vector<VariableSpec> variables_;
    ProbeChangeDetector changes_;
    std::optional<AircraftIdentity> identity_;
    bool identityLogged_ = false;
    domain::TimeMs startedAt_ = 0;
    bool missingReported_ = false;
    std::vector<Pending> pending_;
};

}  // namespace vc::app
