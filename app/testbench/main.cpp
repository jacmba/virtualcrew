// Composition root of virtualcrew-testbench.exe: the real crew, audio and UI on a simulated aircraft.

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTimer>

#include "ControlPanel.h"
#include "FlightScenario.h"
#include "SimulatedAircraft.h"
#include "aircraft/b38m/B38mModule.h"
#include "application/AircraftRegistry.h"
#include "application/CrewSession.h"
#include "infrastructure/audio/QtVoicePlayer.h"
#include "infrastructure/clock/SteadyClock.h"
#include "infrastructure/input/JoystickCapture.h"
#include "infrastructure/input/WindowsButtonInput.h"
#include "infrastructure/persistence/JsonSettingsRepository.h"
#include "infrastructure/web/WebPanelServer.h"
#include "presentation/MainWindow.h"
#include "presentation/Theme.h"

namespace {

constexpr int TICK_MS = 100;
/** Port of the web panel of the testbench, next to the one of the app (47820) so that both can run together */
constexpr quint16 WEB_PANEL_PORT = 47821;

QString settingsPath() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(folder);
    return folder + "/testbench-settings.json";
}

}  // namespace

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    QApplication::setOrganizationName("VirtualCrew");
    QApplication::setApplicationName("VirtualCrew");
    QApplication::setWindowIcon(vc::ui::appIcon());

    QCommandLineParser parser;
    parser.setApplicationDescription("Virtual Crew testbench: simulated aircraft with a control panel");
    parser.addHelpOption();
    parser.addOption({"voices", "Folder of the voices (male/, female/).", "dir"});
    parser.process(application);
    const QString voicesDir = parser.isSet("voices") ? parser.value("voices") : QStringLiteral(VC_VOICES_DIR);

    vc::infra::SteadyClock clock;
    vc::testbench::SimulatedAircraft simulator;
    vc::testbench::FlightScenario scenario(simulator);
    vc::infra::QtVoicePlayer voices(voicesDir);
    vc::infra::JsonSettingsRepository settings(settingsPath());

    vc::app::AircraftRegistry registry;
    registry.add(std::make_unique<vc::b38m::B38mModule>());

    vc::infra::WindowsButtonInput buttons;
    vc::infra::JoystickCapture controllerCapture;

    vc::app::CrewSession session(simulator, voices, settings, clock, registry, &buttons);

    vc::infra::WebPanelServer webPanel(session, session);
    if (!webPanel.listen(WEB_PANEL_PORT)) {
        qWarning("The web panel of the testbench could not listen on port %d", WEB_PANEL_PORT);
    }

    QElapsedTimer sinceLastTick;
    sinceLastTick.start();
    QTimer ticker;
    QObject::connect(&ticker, &QTimer::timeout, [&] {
        scenario.tick(sinceLastTick.restart());
        session.tick();
    });
    ticker.start(TICK_MS);

    int exitCode = 0;
    {
        // the UI unregisters from the session when destroyed: it must go before the session
        vc::ui::MainWindow window(session, session, nullptr, voices.availableVoices(), &controllerCapture);
        window.setWindowTitle(QStringLiteral("Virtual Crew — Testbench"));
        session.setWindowRequestObserver(&window);
        vc::testbench::ControlPanel panel(simulator, scenario);
        QObject::connect(&panel, &vc::testbench::ControlPanel::closeRequested, &window, &vc::ui::MainWindow::quit);

        window.show();
        panel.show();
        exitCode = QApplication::exec();
        ticker.stop();
        session.setWindowRequestObserver(nullptr);
    }
    return exitCode;
}
