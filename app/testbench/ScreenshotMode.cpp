#include "ScreenshotMode.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QScrollArea>
#include <QScrollBar>
#include <QThread>
#include <algorithm>
#include <functional>

#include "application/CrewSession.h"
#include "presentation/AircraftControlsDialog.h"
#include "presentation/BriefingDialog.h"
#include "presentation/MainWindow.h"
#include "presentation/SettingsDialog.h"

namespace vc::testbench {

namespace {

using domain::FlightPhase;

/** Runs the event loop (the ticks of the session and of the scenario fire in it) until the condition holds */
bool waitFor(const std::function<bool()>& condition, int timeoutMs) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        if (condition()) {
            return true;
        }
        QThread::msleep(10);
    }
    return condition();
}

void pause(int ms) {
    waitFor([] { return false; }, ms);
}

QWidget* widgetOf(QLayoutItem* item) { return item != nullptr ? item->widget() : nullptr; }

/** Types values into the line edits of a form: label (start of it, lower case) -> value */
void fillForm(QDialog& dialog, const QList<QPair<QString, QString>>& values) {
    auto* form = dialog.findChild<QFormLayout*>();
    if (form == nullptr) {
        return;
    }
    for (int row = 0; row < form->rowCount(); ++row) {
        auto* label = qobject_cast<QLabel*>(widgetOf(form->itemAt(row, QFormLayout::LabelRole)));
        auto* edit = qobject_cast<QLineEdit*>(widgetOf(form->itemAt(row, QFormLayout::FieldRole)));
        if (label == nullptr || edit == nullptr) {
            continue;
        }
        for (const auto& [key, value] : values) {
            if (label->text().toLower().startsWith(key)) {
                edit->setText(value);
            }
        }
    }
}

class Failure {
public:
    explicit Failure(QString text) : message(std::move(text)) {}
    QString message;
};

class Shots {
public:
    explicit Shots(QString folder) : folder_(std::move(folder)) {}

    void save(const QString& name, const QPixmap& pixmap) const {
        if (pixmap.isNull() || !pixmap.save(QDir(folder_).filePath(name + ".png"), "PNG")) {
            throw Failure(QStringLiteral("Cannot write %1.png").arg(name));
        }
    }

private:
    QString folder_;
};

QGroupBox* groupTitled(QDialog& dialog, const QString& title, bool startsWith = false) {
    for (auto* box : dialog.findChildren<QGroupBox*>()) {
        if (box->title() == title || (startsWith && box->title().startsWith(title))) {
            return box;
        }
    }
    throw Failure(QStringLiteral("The settings window has no group '%1'").arg(title));
}

void settingsShots(const Shots& shots, app::CrewSession& session, ui::MainWindow& window,
                   const std::vector<app::VoiceLanguage>& voices) {
    // Whole content: a tall window shows all the groups without scrolling; the sections are cut from it
    {
        ui::SettingsDialog dialog(session, session, voices, nullptr, &window);
        dialog.resize(440, 1800);
        dialog.show();
        pause(300);
        const int margin = 6;
        // the groups live in the content of the scroll area: grabbing the content leaves the scroll bar out
        QWidget* content = groupTitled(dialog, "Crew")->parentWidget();
        const auto crew = groupTitled(dialog, "Crew")->geometry();
        const auto application = groupTitled(dialog, "Application")->geometry();
        const auto buttons = groupTitled(dialog, "Buttons")->geometry();
        const auto aircraft = groupTitled(dialog, "Transponder")->geometry();
        const auto tests = groupTitled(dialog, "Cockpit tests")->geometry();
        shots.save("settings-crew", content->grab(crew.united(application).adjusted(-margin, -margin, margin, margin)));
        shots.save("settings-buttons", content->grab(buttons.adjusted(-margin, -margin, margin, margin)));
        const QRect both = aircraft.united(QRect(tests.topLeft(), QSize(tests.width(), 150)));
        shots.save("settings-aircraft", content->grab(both.adjusted(-margin, -margin, margin, margin)));
    }
    // The window as it opens, and scrolled to the end (about, license, OK/Apply/Cancel)
    {
        ui::SettingsDialog dialog(session, session, voices, nullptr, &window);
        dialog.resize(440, 620);
        dialog.show();
        pause(300);
        shots.save("settings-top", dialog.grab());
        if (auto* scroll = dialog.findChild<QScrollArea*>()) {
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
        }
        pause(300);
        shots.save("settings-bottom", dialog.grab());
    }
    // The aircraft-specific controls, opened on the Fenix with general bindings to show as a reference
    {
        std::vector<ui::AircraftControlsDialog::Aircraft> aircraft;
        for (const auto& module : session.aircraftModules().modules()) {
            aircraft.push_back({module->id(), QString::fromStdString(module->displayName())});
        }
        std::stable_partition(aircraft.begin(), aircraft.end(),
                              [](const ui::AircraftControlsDialog::Aircraft& a) { return a.id == "a32x"; });
        app::EffectiveBindings general;
        general.primary = session.settings().primaryButton;
        general.secondary = session.settings().secondaryButton;
        general.softMute = session.settings().softMuteButton;
        ui::AircraftControlsDialog dialog(std::move(aircraft), general, {}, nullptr, &window);
        dialog.show();
        pause(300);
        shots.save("settings-aircraft-controls", dialog.grab());
    }
}

}  // namespace

QString captureScreenshots(const QString& folder, app::CrewSession& session, app::VoicePort& voices,
                           ui::MainWindow& window, const std::vector<app::VoiceLanguage>& availableVoices) {
    try {
        QDir().mkpath(folder);
        const Shots shots(folder);
        const auto phaseIs = [&](FlightPhase phase) { return session.status().phase == phase; };
        const auto expect = [](bool ok, const char* what) {
            if (!ok) {
                throw Failure(QStringLiteral("Timed out waiting for %1").arg(QLatin1String(what)));
            }
        };

        window.show();
        expect(waitFor([&] { return !session.status().moduleName.empty(); }, 15000), "the aircraft module");
        // the settings window with the default settings (volume 100 %): the volume is muted afterwards
        settingsShots(shots, session, window, availableVoices);
        voices.setVolume(0.0);

        // Preparation: countdown, flow running, takeoff briefing available
        session.startFlight();
        expect(waitFor([&] {
                   return phaseIs(FlightPhase::Preflight) && !session.status().flowItem.empty() &&
                          session.status().preflightRemainingS < 1795;
               }, 30000),
               "the preparation flow");
        pause(6000);  // a few lines in the crew log
        expect(waitFor([&] { return !session.status().flowItem.empty(); }, 10000), "a flow running");
        shots.save("main-preflight", window.grab());
        {
            ui::BriefingDialog dialog(domain::BriefingKind::Takeoff, session, session, &window);
            fillForm(dialog, {{"runway", "27L"}, {"sid", "LARA2A"}, {"initial altitude", "5000"}, {"qnh", "1013"},
                              {"v1", "140"}, {"vr", "145"}, {"v2", "150"}, {"takeoff thrust", "TO-1"},
                              {"cruise altitude", "FL350"}, {"landing elevation", "500"},
                              {"engine failure", "STANDARD"}, {"threats", "NONE"}});
            dialog.resize(520, dialog.sizeHint().height());
            dialog.show();
            pause(300);
            shots.save("main-briefing", dialog.grab());
        }

        // Before start: the checklist waits for the answer of the pilot
        for (int i = 0; i < 10 && !phaseIs(FlightPhase::BeforeStart); ++i) {
            session.nextPhase();
            pause(1000);
        }
        expect(phaseIs(FlightPhase::BeforeStart), "the phase Before start");
        session.pressPrimary();
        expect(waitFor([&] { return session.status().checklistStep == domain::ChecklistStep::AwaitingResponse; },
                       20000),
               "the checklist waiting for the answer");
        pause(1500);
        shots.save("main-checklist", window.grab());
        shots.save("main-phase", window.grab(QRect(0, 92, window.width(), 76)));
    } catch (const Failure& failure) {
        return failure.message;
    }
    return {};
}

}  // namespace vc::testbench
