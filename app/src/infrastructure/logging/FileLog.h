// Diagnostics log file: the app has no console, so Qt messages go to a file the user can send.
#pragma once

#include <QString>

namespace vc::infra {

/**
 * Installs a Qt message handler that appends every message to `<Documents>/VirtualCrew/virtualcrew.log`.
 * The previous log is kept as virtualcrew.previous.log. Messages are still forwarded to the previous handler.
 */
void installFileLog();

/** Path of the current log file. */
QString fileLogPath();

}  // namespace vc::infra
