#pragma once

#include <QSystemTrayIcon>

#include "application/CrewCommands.h"

class QAction;
class QMenu;
class QWidget;

namespace vc::ui {

/** System tray icon: show/hide the window, quit; the tooltip shows the flight phase */
class TrayIcon final : public QSystemTrayIcon, public app::StatusObserver {
    Q_OBJECT
public:
    TrayIcon(QWidget& window, app::CrewQueries& queries, QObject* parent = nullptr);
    ~TrayIcon() override;

    void statusChanged(const app::CrewStatusView& status) override;

signals:
    /** The Quit menu entry was chosen */
    void quitRequested();

private:
    void toggleWindow();
    void showMenu();
    void updateMenu();

    QWidget& window_;
    app::CrewQueries& queries_;
    QMenu* menu_ = nullptr;
    QAction* toggleAction_ = nullptr;
    QString lastTooltip_;
};

}  // namespace vc::ui
