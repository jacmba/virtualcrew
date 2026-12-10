#pragma once

#include "application/ports/DiagnosticLog.h"

namespace vc::infra {

/** The diagnostic log through Qt's logging: virtualcrew.log once installFileLog() is installed */
class QtDiagnosticLog final : public app::DiagnosticLog {
public:
    void info(const std::string& message) override;
    void warning(const std::string& message) override;
};

}  // namespace vc::infra
