#pragma once

#include <QIcon>
#include <QString>

namespace vc::ui {

/** Style sheet of the dark "cockpit" theme, applied to the main window (dialogs inherit it) */
QString cockpitStyleSheet();

/** Gear icon drawn with QPainter, for the settings button */
QIcon gearIcon();

/** Application / tray icon drawn with QPainter */
QIcon appIcon();

}  // namespace vc::ui
