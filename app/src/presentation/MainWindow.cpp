#include "presentation/MainWindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

#include "presentation/BriefingDialog.h"
#include "presentation/SettingsDialog.h"
#include "presentation/Theme.h"

namespace vc::ui {

namespace {

constexpr int MAX_LOG_ROWS = 300;

QString fromStd(const std::string& text) {
    return QString::fromStdString(text);
}

/** Sets the text only when it changed (the status arrives 10 times per second) */
void setText(QLabel* label, const QString& text) {
    if (label->text() != text) {
        label->setText(text);
    }
}

/** Sets a dynamic style property and refreshes the style only when it changed */
void setDynamic(QWidget* widget, const char* name, const QString& value) {
    if (widget->property(name).toString() != value) {
        widget->setProperty(name, value);
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
    }
}

QLabel* makeLabel(const QString& text, const char* role, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    if (role != nullptr) {
        label->setProperty("role", role);
    }
    return label;
}

QFrame* makeCard(QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setProperty("card", true);
    return card;
}

bool sameEntry(const app::LogEntry& a, const app::LogEntry& b) {
    return a.time == b.time && a.kind == b.kind && a.text == b.text;
}

}  // namespace

MainWindow::MainWindow(app::CrewCommands& commands, app::CrewQueries& queries, QWidget* parent,
                       std::vector<app::VoiceLanguage> voiceLanguages, app::ControllerCapture* controllers)
    : QMainWindow(parent),
      commands_(commands),
      queries_(queries),
      voiceLanguages_(std::move(voiceLanguages)),
      controllers_(controllers) {
    setWindowTitle(tr("Virtual Crew"));
    setWindowIcon(appIcon());
    setStyleSheet(cockpitStyleSheet());
    setMinimumSize(420, 560);
    resize(460, 760);
    buildUi();

    queries_.addObserver(this);
    statusChanged(queries_.status());
}

MainWindow::~MainWindow() {
    queries_.removeObserver(this);
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    layout->addWidget(buildHeader());

    phase_ = makeLabel(QString(), "phase", central);
    phase_->setWordWrap(true);
    layout->addWidget(makeLabel(tr("PHASE"), "section", central));
    auto* phaseRow = new QHBoxLayout();
    phaseRow->setSpacing(4);
    phaseRow->addWidget(phase_, 1);
    // Force the flight phase one step back or forward (e.g. after restarting the app in flight)
    phasePrevious_ = new QPushButton(QStringLiteral("◀"), central);
    phasePrevious_->setProperty("role", "phaseStep");
    phasePrevious_->setToolTip(tr("Previous phase"));
    phasePrevious_->setFixedSize(30, 22);
    connect(phasePrevious_, &QPushButton::clicked, this, [this] { commands_.previousPhase(); });
    phaseNext_ = new QPushButton(QStringLiteral("▶"), central);
    phaseNext_->setProperty("role", "phaseStep");
    phaseNext_->setToolTip(tr("Next phase"));
    phaseNext_->setFixedSize(30, 22);
    connect(phaseNext_, &QPushButton::clicked, this, [this] { commands_.nextPhase(); });
    phaseRow->addWidget(phasePrevious_);
    phaseRow->addWidget(phaseNext_);
    layout->addLayout(phaseRow);
    layout->addWidget(buildPreflightCard());

    // Primary button: a label inside lets the text wrap on narrow windows
    primary_ = new QPushButton(central);
    primary_->setProperty("role", "primary");
    primary_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    auto* primaryLayout = new QHBoxLayout(primary_);
    primaryLayout->setContentsMargins(10, 6, 10, 6);
    primaryText_ = new QLabel(primary_);
    primaryText_->setProperty("role", "primaryText");
    primaryText_->setAlignment(Qt::AlignCenter);
    primaryText_->setWordWrap(true);
    primaryText_->setAttribute(Qt::WA_TransparentForMouseEvents);
    primaryLayout->addWidget(primaryText_);
    connect(primary_, &QPushButton::clicked, this, [this] { commands_.pressPrimary(); });
    layout->addWidget(primary_);
    sayText_ = makeLabel(QString(), "muted", central);
    sayText_->setWordWrap(true);
    sayText_->setAlignment(Qt::AlignCenter);
    sayText_->setVisible(false);
    layout->addWidget(sayText_);
    micWarning_ = makeLabel(QString(), nullptr, central);
    micWarning_->setProperty("state", QStringLiteral("error"));
    micWarning_->setWordWrap(true);
    micWarning_->setAlignment(Qt::AlignCenter);
    micWarning_->setVisible(false);
    layout->addWidget(micWarning_);

    secondary_ = new QPushButton(tr("Secondary"), central);
    secondary_->setProperty("role", "secondary");
    connect(secondary_, &QPushButton::clicked, this, [this] { commands_.pressSecondary(); });
    layout->addWidget(secondary_);

    layout->addWidget(buildChecklistCard());

    // Flight buttons
    auto* flight = new QGridLayout();
    flight->setSpacing(6);
    startFlight_ = new QPushButton(tr("Start flight"), central);
    takeoffBriefing_ = new QPushButton(tr("Takeoff briefing"), central);
    approachBriefing_ = new QPushButton(tr("Approach briefing"), central);
    resetFlight_ = new QPushButton(tr("Reset flight"), central);
    resetFlight_->setProperty("role", "danger");
    flight->addWidget(startFlight_, 0, 0);
    flight->addWidget(resetFlight_, 0, 1);
    flight->addWidget(takeoffBriefing_, 1, 0);
    flight->addWidget(approachBriefing_, 1, 1);
    connect(startFlight_, &QPushButton::clicked, this, [this] { commands_.startFlight(); });
    connect(takeoffBriefing_, &QPushButton::clicked, this, [this] { openBriefing(domain::BriefingKind::Takeoff); });
    connect(approachBriefing_, &QPushButton::clicked, this, [this] { openBriefing(domain::BriefingKind::Approach); });
    connect(resetFlight_, &QPushButton::clicked, this, [this] { confirmReset(); });
    layout->addLayout(flight);

    // Log
    layout->addWidget(makeLabel(tr("CREW LOG"), "section", central));
    log_ = new QListWidget(central);
    log_->setWordWrap(true);
    log_->setTextElideMode(Qt::ElideNone);
    log_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    log_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    log_->setSelectionMode(QAbstractItemView::NoSelection);
    log_->setFocusPolicy(Qt::NoFocus);
    log_->setMinimumHeight(120);
    layout->addWidget(log_, 1);

    setCentralWidget(central);
}

QWidget* MainWindow::buildHeader() {
    auto* card = makeCard(this);
    auto* row = new QHBoxLayout(card);
    row->setContentsMargins(12, 8, 8, 8);

    auto* texts = new QVBoxLayout();
    texts->setSpacing(2);
    auto* connection = new QHBoxLayout();
    connection->setSpacing(6);
    connectionDot_ = new QLabel(QStringLiteral("●"), card);
    connectionText_ = makeLabel(QString(), "title", card);
    connection->addWidget(connectionDot_);
    connection->addWidget(connectionText_);
    connection->addStretch(1);
    texts->addLayout(connection);
    aircraftTitle_ = new QLabel(card);
    aircraftTitle_->setWordWrap(true);
    moduleText_ = makeLabel(QString(), "muted", card);
    moduleText_->setWordWrap(true);
    texts->addWidget(aircraftTitle_);
    texts->addWidget(moduleText_);
    row->addLayout(texts, 1);

    // Voice recognition: green microphone when listening, orange and crossed out when muted
    micIcon_ = new QLabel(card);
    micIcon_->setFixedSize(30, 30);
    micIcon_->setVisible(false);
    row->addWidget(micIcon_, 0, Qt::AlignTop);

    auto* gear = new QToolButton(card);
    gear->setIcon(gearIcon());
    gear->setIconSize(QSize(26, 26));
    gear->setToolTip(tr("Settings"));
    connect(gear, &QToolButton::clicked, this, [this] { openSettings(); });
    row->addWidget(gear, 0, Qt::AlignTop);
    return card;
}

QWidget* MainWindow::buildChecklistCard() {
    auto* card = makeCard(this);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(3);

    layout->addWidget(makeLabel(tr("CHECKLIST"), "section", card));
    checklistName_ = makeLabel(QString(), "title", card);
    checklistItem_ = makeLabel(QString(), "item", card);
    checklistItem_->setWordWrap(true);
    checklistStep_ = new QLabel(card);
    doneChecklists_ = makeLabel(QString(), "muted", card);
    doneChecklists_->setWordWrap(true);
    flowItem_ = new QLabel(card);
    flowItem_->setWordWrap(true);
    runningCheck_ = new QLabel(card);
    runningCheck_->setWordWrap(true);
    for (auto* label : {checklistName_, checklistItem_, checklistStep_, doneChecklists_, flowItem_, runningCheck_}) {
        layout->addWidget(label);
    }
    return card;
}

QWidget* MainWindow::buildPreflightCard() {
    preflightCard_ = makeCard(this);
    auto* layout = new QVBoxLayout(preflightCard_);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(6);

    auto* row = new QHBoxLayout();
    row->addWidget(makeLabel(tr("PREFLIGHT"), "section", preflightCard_));
    row->addStretch(1);
    preflightTime_ = makeLabel(QStringLiteral("00:00"), "countdown", preflightCard_);
    row->addWidget(preflightTime_);
    layout->addLayout(row);

    preflightBar_ = new QProgressBar(preflightCard_);
    preflightBar_->setTextVisible(false);
    preflightBar_->setRange(0, 1000);
    preflightBar_->setFixedHeight(8);
    layout->addWidget(preflightBar_);

    preflightAccelerate_ = new QPushButton(tr("Accelerate \u00d730"), preflightCard_);
    preflightAccelerate_->setCheckable(true);
    // Clicking only asks the crew; the checked look follows the status (the request can be refused)
    connect(preflightAccelerate_, &QPushButton::clicked, this, [this] {
        commands_.togglePreflightAcceleration();
        updatePreflight(queries_.status());
    });
    layout->addWidget(preflightAccelerate_);
    preflightCard_->setVisible(false);
    return preflightCard_;
}

void MainWindow::updatePreflight(const app::CrewStatusView& status) {
    const bool show = status.phase == domain::FlightPhase::Preflight && status.preflightDurationS > 0;
    if (preflightCard_->isVisible() != show) {
        preflightCard_->setVisible(show);
    }
    if (!show) {
        return;
    }
    const int remaining = std::clamp(status.preflightRemainingS, 0, status.preflightDurationS);
    setText(preflightTime_, QStringLiteral("%1:%2")
                                .arg(remaining / 60, 2, 10, QLatin1Char('0'))
                                .arg(remaining % 60, 2, 10, QLatin1Char('0')));
    const int progress =
        static_cast<int>(1000LL * (status.preflightDurationS - remaining) / status.preflightDurationS);
    if (preflightBar_->value() != progress) {
        preflightBar_->setValue(progress);
    }
    const QString label = status.preflightAccelerated ? tr("Normal speed") : tr("Accelerate \u00d730");
    if (preflightAccelerate_->text() != label) {
        preflightAccelerate_->setText(label);
    }
    if (preflightAccelerate_->isChecked() != status.preflightAccelerated) {
        preflightAccelerate_->setChecked(status.preflightAccelerated);
    }
}

void MainWindow::statusChanged(const app::CrewStatusView& status) {
    // Header
    QString connection;
    const char* state = "error";
    switch (status.connection) {
        case app::ConnectionState::Connected:
            connection = tr("Connected to the simulator");
            state = "ok";
            break;
        case app::ConnectionState::Connecting:
            connection = tr("Connecting...");
            state = "warn";
            break;
        case app::ConnectionState::Disconnected: connection = tr("Simulator not connected"); break;
    }
    setDynamic(connectionDot_, "state", state);
    setText(connectionText_, connection);
    setText(aircraftTitle_, status.aircraftTitle.empty() ? QStringLiteral("-") : fromStd(status.aircraftTitle));
    if (!status.moduleName.empty()) {
        setText(moduleText_, fromStd(status.moduleName));
        setDynamic(moduleText_, "state", QString());
    } else if (!status.aircraftTitle.empty()) {
        setText(moduleText_, tr("Aircraft not supported"));
        setDynamic(moduleText_, "state", QStringLiteral("warn"));
    } else {
        setText(moduleText_, tr("No aircraft loaded"));
        setDynamic(moduleText_, "state", QString());
    }

    // Phase and buttons
    setText(phase_, QString::fromUtf8(domain::toString(status.phase).data(),
                                      static_cast<qsizetype>(domain::toString(status.phase).size())));
    const bool inFlight = status.phase != domain::FlightPhase::Idle;
    phasePrevious_->setEnabled(inFlight);
    phaseNext_->setEnabled(inFlight);
    const auto& action = status.nextAction.empty() ? status.primaryHint : status.nextAction;
    const auto& voice = status.voice;
    const bool hasAction = voice.enabled || !action.empty();
    if (voice.enabled) {
        // voice recognition: the primary button is the microphone switch, the orders are spoken
        QString text;
        if (!voice.available) {
            text = tr("Speech recognition not available");
        } else if (voice.hardMuted) {
            text = tr("Muted - press to listen");
        } else if (voice.softMuted) {
            text = tr("Muted while you talk to ATC");
        } else {
            text = tr("Listening - press to mute");
        }
        setText(primaryText_, text);
        primary_->setToolTip(voice.available ? tr("Primary button: mutes and unmutes the microphone")
                                             : fromStd(voice.unavailableReason));
        QStringList say;
        for (const auto& phrase : voice.say) {
            say << QStringLiteral("“%1”").arg(fromStd(phrase));
        }
        QString hint = voice.listening() && !say.isEmpty() ? tr("Say: %1").arg(say.join(tr(" or "))) : QString();
        if (voice.listening() && voice.briefingStage == app::VoiceStatus::BriefingStage::Dictating) {
            hint = tr("%1 briefing: say “any questions” to finish").arg(fromStd(voice.briefingName));
        }
        setText(sayText_, hint);
        sayText_->setVisible(!sayText_->text().isEmpty());
    } else {
        setText(primaryText_, hasAction ? fromStd(action) : QStringLiteral("-"));
        primary_->setToolTip(hasAction ? fromStd(action) : QString());
        sayText_->setVisible(false);
    }
    // a microphone that is open but delivers nothing: the recognizer hears nothing and the user must know why
    setText(micWarning_, voice.microphoneProblem != app::MicrophoneProblem::None
                             ? QStringLiteral("\u26A0 ") + fromStd(voice.microphoneProblemText())
                             : QString());
    micWarning_->setVisible(!micWarning_->text().isEmpty());
    if (primary_->isEnabled() != hasAction) {
        primary_->setEnabled(hasAction);
    }
    const int micState = voice.enabled && voice.available ? (voice.muted() ? 2 : 1) : 0;
    if (micState != micState_) {
        micState_ = micState;
        micIcon_->setVisible(micState != 0);
        if (micState != 0) {
            micIcon_->setPixmap(microphoneIcon(micState == 2).pixmap(26, 26));
        }
    }
    micIcon_->setToolTip(micState == 1 ? tr("Listening") : tr("Muted"));

    updatePreflight(status);

    // Checklist
    const bool checklistRunning = !status.checklistName.empty();
    setText(checklistName_, checklistRunning ? fromStd(status.checklistName) : tr("No checklist running"));
    setDynamic(checklistName_, "role", checklistRunning ? "title" : "muted");
    setText(checklistItem_, fromStd(status.checklistItem));
    checklistItem_->setVisible(!status.checklistItem.empty());
    switch (status.checklistStep) {
        case domain::ChecklistStep::AwaitingResponse:
            setText(checklistStep_, tr("Awaiting your response (primary button)"));
            setDynamic(checklistStep_, "state", QStringLiteral("info"));
            break;
        case domain::ChecklistStep::Discrepancy:
            setText(checklistStep_, tr("Discrepancy: correct it or respond again"));
            setDynamic(checklistStep_, "state", QStringLiteral("error"));
            break;
        case domain::ChecklistStep::None:
            setText(checklistStep_, QString());
            setDynamic(checklistStep_, "state", QString());
            break;
    }
    checklistStep_->setVisible(status.checklistStep != domain::ChecklistStep::None);

    QStringList done;
    for (const auto& name : status.doneChecklists) {
        done << fromStd(name);
    }
    setText(doneChecklists_, tr("Done: %1").arg(done.join(QStringLiteral(", "))));
    doneChecklists_->setVisible(!done.isEmpty());
    setText(flowItem_, status.flowName.empty()
                           ? tr("Flow: %1").arg(fromStd(status.flowItem))
                           : QStringLiteral("%1: %2").arg(fromStd(status.flowName), fromStd(status.flowItem)));
    flowItem_->setVisible(!status.flowItem.empty());
    setText(runningCheck_, tr("Check: %1").arg(fromStd(status.runningCheck)));
    runningCheck_->setVisible(!status.runningCheck.empty());

    // Flight buttons
    const auto markDone = [](QPushButton* button, const QString& title, bool done) {
        const QString text = done ? title + QStringLiteral(" ✓") : title;
        if (button->text() != text) {
            button->setText(text);
        }
        setDynamic(button, "role", done ? QStringLiteral("done") : QString());
    };
    markDone(takeoffBriefing_, tr("Takeoff briefing"), status.takeoffBriefingDone);
    markDone(approachBriefing_, tr("Approach briefing"), status.approachBriefingDone);

    updateLog(status);
}

void MainWindow::updateLog(const app::CrewStatusView& status) {
    const auto& entries = status.log;
    if (entries.empty() && !lastLogged_) {
        return;
    }
    if (!entries.empty() && lastLogged_ && sameEntry(entries.back(), *lastLogged_)) {
        return;  // nothing new, the common case
    }

    // Find the first new entry: the one after the last entry already shown
    std::size_t first = 0;
    if (lastLogged_) {
        bool found = false;
        for (std::size_t i = entries.size(); i > 0; --i) {
            if (sameEntry(entries[i - 1], *lastLogged_)) {
                first = i;
                found = true;
                break;
            }
        }
        if (!found) {  // the log was cleared or replaced
            log_->clear();
        }
    }
    if (entries.empty()) {
        lastLogged_.reset();
        return;
    }
    if (!logOrigin_ || log_->count() == 0) {
        logOrigin_ = entries.front().time;
    }

    auto* bar = log_->verticalScrollBar();
    const bool atBottom = bar->value() >= bar->maximum() - 4;
    for (std::size_t i = first; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const auto seconds = std::max<domain::TimeMs>(0, entry.time - *logOrigin_) / 1000;
        const auto stamp = QStringLiteral("%1:%2")
                               .arg(seconds / 60, 2, 10, QLatin1Char('0'))
                               .arg(seconds % 60, 2, 10, QLatin1Char('0'));
        QString text;
        auto* item = new QListWidgetItem();
        QFont font = log_->font();
        switch (entry.kind) {
            case app::LogEntry::Kind::Speech:
                text = QStringLiteral("%1  “%2”").arg(stamp, fromStd(entry.text));
                item->setForeground(QColor("#9ecbff"));
                font.setBold(true);
                break;
            case app::LogEntry::Kind::Event:
                text = QStringLiteral("%1  %2").arg(stamp, fromStd(entry.text));
                item->setForeground(QColor("#8b98a5"));
                break;
            case app::LogEntry::Kind::Info:
                text = QStringLiteral("%1  %2").arg(stamp, fromStd(entry.text));
                item->setForeground(QColor("#f0b429"));
                font.setItalic(true);
                break;
        }
        item->setText(text);
        item->setFont(font);
        log_->addItem(item);
    }
    while (log_->count() > MAX_LOG_ROWS) {
        delete log_->takeItem(0);
    }
    lastLogged_ = entries.back();
    if (atBottom) {
        log_->scrollToBottom();
    }
}

void MainWindow::showWindowRequested() {
    showNormal();
    raise();
    activateWindow();
}

void MainWindow::quitRequested() {
    quit();
}

void MainWindow::quit() {
    quitting_ = true;
    close();
    QCoreApplication::quit();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (quitting_) {
        event->accept();
        return;
    }
    event->ignore();
    hide();
}

void MainWindow::openSettings() {
    SettingsDialog dialog(commands_, queries_, voiceLanguages_, controllers_, this);
    dialog.setDumpInputEventsHandler(dumpInputEvents_);
    dialog.setProbe(probe_, probeFile_);
    dialog.exec();
}

void MainWindow::openBriefing(domain::BriefingKind kind) {
    BriefingDialog dialog(kind, commands_, queries_, this);
    dialog.exec();
}

void MainWindow::confirmReset() {
    const auto answer = QMessageBox::question(this, tr("Reset flight"),
                                              tr("Reset the flight? The crew goes back to idle and the checklists, "
                                                 "flows and briefings are forgotten."),
                                              QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer == QMessageBox::Yes) {
        commands_.resetFlight();
    }
}

}  // namespace vc::ui
