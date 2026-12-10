#include "infrastructure/logging/QtDiagnosticLog.h"

#include <QDebug>

namespace vc::infra {

void QtDiagnosticLog::info(const std::string& message) {
    qInfo().noquote() << QString::fromStdString(message);
}

void QtDiagnosticLog::warning(const std::string& message) {
    qWarning().noquote() << QString::fromStdString(message);
}

}  // namespace vc::infra
