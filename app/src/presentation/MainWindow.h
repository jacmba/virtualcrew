#pragma once

#include <QMainWindow>
#include <QStringList>
#include <vector>

#include "application/VoiceLanguage.h"
#include <functional>
#include <optional>

#include "application/CrewCommands.h"
#include "application/CrewSession.h"
#include "application/ports/ControllerCapture.h"

namespace vc::app {
class AircraftProbe;
}

class QLabel;
class QProgressBar;
class QListWidget;
class QPushButton;
class QToolButton;
class QWidget;

namespace vc::ui {

/**
 * Main window: connection and aircraft, phase, primary/secondary buttons, checklist, flight buttons and crew log.
 * Registers itself as status observer; closing it only hides it (the app lives in the tray) until quit() is called.
 */
class MainWindow final : public QMainWindow, public app::StatusObserver, public app::WindowRequestObserver {
    Q_OBJECT
public:
    MainWindow(app::CrewCommands& commands, app::CrewQueries& queries, QWidget* parent = nullptr,
               std::vector<app::VoiceLanguage> voiceLanguages = {{"en", "English", {"male", "female"}}},
               app::ControllerCapture* controllers = nullptr);
    ~MainWindow() override;

    /** Diagnostic hook shown as a button in the settings (e.g. dump the input events); not shown if not set */
    void setDumpInputEventsHandler(std::function<void()> handler) { dumpInputEvents_ = std::move(handler); }
    /** Diagnostic probe of the aircraft variables shown in the settings (see SettingsDialog::setProbe); not shown if null */
    void setProbe(app::AircraftProbe* probe, QString defaultFile) {
        probe_ = probe;
        probeFile_ = std::move(defaultFile);
    }

    // app::StatusObserver
    void statusChanged(const app::CrewStatusView& status) override;
    // app::WindowRequestObserver
    void showWindowRequested() override;
    void quitRequested() override;

public slots:
    /** Really quits: lets the window close and ends the application */
    void quit();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    QWidget* buildHeader();
    QWidget* buildChecklistCard();
    QWidget* buildPreflightCard();
    void updatePreflight(const app::CrewStatusView& status);
    void openSettings();
    void openBriefing(domain::BriefingKind kind);
    void confirmReset();
    void updateLog(const app::CrewStatusView& status);

    app::CrewCommands& commands_;
    app::CrewQueries& queries_;
    std::vector<app::VoiceLanguage> voiceLanguages_;
    app::ControllerCapture* controllers_ = nullptr;
    std::function<void()> dumpInputEvents_;
    app::AircraftProbe* probe_ = nullptr;
    QString probeFile_;
    bool quitting_ = false;

    // Header
    QLabel* connectionDot_ = nullptr;
    QLabel* connectionText_ = nullptr;
    QLabel* aircraftTitle_ = nullptr;
    QLabel* moduleText_ = nullptr;
    // Phase and crew buttons
    QLabel* phase_ = nullptr;
    QPushButton* phasePrevious_ = nullptr;
    QPushButton* phaseNext_ = nullptr;
    QPushButton* primary_ = nullptr;
    QLabel* primaryText_ = nullptr;
    /** Voice recognition: what can be said now, and the microphone state next to the settings button */
    QLabel* sayText_ = nullptr;
    /** Warning of a microphone that delivers nothing (voice recognition) */
    QLabel* micWarning_ = nullptr;
    QLabel* micIcon_ = nullptr;
    /** The state the microphone icon shows: 0 hidden, 1 listening, 2 muted */
    int micState_ = 0;
    QPushButton* secondary_ = nullptr;
    // Preflight countdown card
    QWidget* preflightCard_ = nullptr;
    QLabel* preflightTime_ = nullptr;
    QProgressBar* preflightBar_ = nullptr;
    QPushButton* preflightAccelerate_ = nullptr;
    // Checklist card
    QLabel* checklistName_ = nullptr;
    QLabel* checklistItem_ = nullptr;
    QLabel* checklistStep_ = nullptr;
    QLabel* doneChecklists_ = nullptr;
    QLabel* flowItem_ = nullptr;
    QLabel* runningCheck_ = nullptr;
    // Flight buttons
    QPushButton* startFlight_ = nullptr;
    QPushButton* takeoffBriefing_ = nullptr;
    QPushButton* approachBriefing_ = nullptr;
    QPushButton* resetFlight_ = nullptr;
    // Log
    QListWidget* log_ = nullptr;
    /** Last entry appended to the list, to append only the new ones */
    std::optional<app::LogEntry> lastLogged_;
    std::optional<domain::TimeMs> logOrigin_;
};

}  // namespace vc::ui
