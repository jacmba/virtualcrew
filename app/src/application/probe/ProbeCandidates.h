#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "application/ports/SimulatorPort.h"

namespace vc::app {

/** The variables of a candidate file and the lines which could not be understood */
struct ProbeCandidates {
    std::vector<VariableSpec> variables;
    /** "line 12: ..." */
    std::vector<std::string> errors;
};

/**
 * Parses a candidate file: one variable per line, `L:NAME` or `A:SIMVAR NAME, unit` (unit "number" if omitted; an L: variable is
 * always read as a number). `#` starts a comment, blank lines are ignored, repeated variables are kept once. Accepts CRLF and a
 * UTF-8 byte order mark.
 */
ProbeCandidates parseProbeCandidates(std::string_view text);

}  // namespace vc::app
