#pragma once

#include <string>
#include <vector>

#include "application/ports/SimulatorPort.h"
#include "domain/VariableReader.h"

namespace vc::app {

/**
 * Reading of arbitrary variables of the loaded aircraft for the "Probe aircraft variables" diagnostic (driven port).
 * Independent of the variables the crew reads (SimulatorPort::subscribe): it works with any aircraft, supported or not.
 * Implemented by the SimConnect adapter and by the simulated aircraft of the testbench.
 */
class ProbePort {
public:
    virtual ~ProbePort() = default;

    /** Replaces the probed variables ("A:" simulation variables with their unit, "L:" local variables); empty stops the probe */
    virtual void probeSubscribe(const std::vector<VariableSpec>& variables) = 0;

    /** Latest values of the probed variables, keyed by VariableSpec::name. NaN until received (or never, if rejected). */
    [[nodiscard]] virtual const domain::VariableReader& probeValues() const = 0;

    /** Problems found since the last call, e.g. a simulation variable the simulator rejected; each one line of text */
    virtual std::vector<std::string> takeProbeProblems() = 0;
};

/** Output of the probe (driven port): a dedicated file the user can send, next to the application log */
class ProbeLog {
public:
    virtual ~ProbeLog() = default;

    /** Starts a new file; returns its path, empty if it could not be created */
    virtual std::string open() = 0;

    /** Appends a line (the adapter adds the time stamp) */
    virtual void write(const std::string& line) = 0;

    virtual void close() = 0;
};

}  // namespace vc::app
