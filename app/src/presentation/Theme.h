#pragma once

#include <QIcon>
#include <QString>

namespace vc::ui {

/** Style sheet of the dark "cockpit" theme, applied to the main window (dialogs inherit it) */
QString cockpitStyleSheet();

/** Gear icon drawn with QPainter, for the settings button */
QIcon gearIcon();

/**
 * Microphone icon for the voice recognition: green when the crew is listening, orange and crossed out when it is muted
 * (hard or soft)
 */
QIcon microphoneIcon(bool muted);

/** Application / tray icon drawn with QPainter */
QIcon appIcon();

}  // namespace vc::ui
