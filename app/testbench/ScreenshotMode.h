#pragma once

#include <QString>
#include <QStringList>
#include <vector>

#include "application/VoiceLanguage.h"

namespace vc::app {
class CrewSession;
class VoicePort;
}  // namespace vc::app

namespace vc::ui {
class MainWindow;
}  // namespace vc::ui

namespace vc::testbench {

/**
 * Screenshot mode of the testbench (docs/manual/capture_screenshots.py): with the offscreen platform, grabs the main
 * window, the settings window and the briefing dialog at the interesting moments of a flight driven through the command
 * interface of the session, and writes them as PNG files into the folder. Nothing is shown on the desktop.
 * The caller keeps the usual ticks running (they fire while this function waits).
 * Returns an empty string on success, else the reason of the failure.
 */
QString captureScreenshots(const QString& folder, app::CrewSession& session, app::VoicePort& voices,
                           ui::MainWindow& window, const std::vector<app::VoiceLanguage>& availableVoices);

}  // namespace vc::testbench
