#include "presentation/TrayIcon.h"

#include <QAction>
#include <QCursor>
#include <QMenu>
#include <QWidget>

#include "presentation/Theme.h"

namespace vc::ui {

TrayIcon::TrayIcon(QWidget& window, app::CrewQueries& queries, QObject* parent)
    : QSystemTrayIcon(appIcon(), parent), window_(window), queries_(queries) {
    menu_ = new QMenu();
    toggleAction_ = menu_->addAction(tr("Show"));
    connect(toggleAction_, &QAction::triggered, this, [this] { toggleWindow(); });
    menu_->addSeparator();
    connect(menu_->addAction(tr("Quit")), &QAction::triggered, this, &TrayIcon::quitRequested);
    connect(menu_, &QMenu::aboutToShow, this, [this] { updateMenu(); });

    connect(this, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Context) {
            showMenu();
        } else if (reason == QSystemTrayIcon::DoubleClick) {
            toggleWindow();
        }
    });

    queries_.addObserver(this);
    statusChanged(queries_.status());
}

TrayIcon::~TrayIcon() {
    queries_.removeObserver(this);
    delete menu_;
}

void TrayIcon::statusChanged(const app::CrewStatusView& status) {
    const auto name = domain::toString(status.phase);
    const auto phase = QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()));
    const QString tooltip = tr("Virtual Crew - %1").arg(phase);
    if (tooltip != lastTooltip_) {
        lastTooltip_ = tooltip;
        setToolTip(tooltip);
    }
}

void TrayIcon::toggleWindow() {
    if (window_.isVisible() && !window_.isMinimized()) {
        window_.hide();
    } else {
        window_.showNormal();
        window_.raise();
        window_.activateWindow();
    }
}

void TrayIcon::showMenu() {
    menu_->popup(QCursor::pos());
    menu_->activateWindow();
}

void TrayIcon::updateMenu() {
    toggleAction_->setText(window_.isVisible() && !window_.isMinimized() ? tr("Hide") : tr("Show"));
}

}  // namespace vc::ui
