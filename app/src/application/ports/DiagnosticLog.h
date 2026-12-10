#pragma once

#include <string>

namespace vc::app {

/** Diagnostic log for the user to send with a bug report (driven port): the log file of the application */
class DiagnosticLog {
public:
    virtual ~DiagnosticLog() = default;

    virtual void info(const std::string& message) = 0;
    virtual void warning(const std::string& message) = 0;
};

}  // namespace vc::app
