// Composition root of virtualcrew-testbench.exe: the real crew, audio and UI on a simulated aircraft.

#include <cstdio>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include "ControlPanel.h"
#include "FlightScenario.h"
#include "ScreenshotMode.h"
#include "SimulatedAircraft.h"
#include "TimelineMode.h"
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

/** True when the command line has the option (looked at before QApplication exists, to choose the platform plugin) */
bool hasOption(int argc, char* argv[], const char* name) {
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], name) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

int main(int argc, char* argv[]) {
    // --offscreen / --screenshots: no window on the desktop (used by docs/manual/capture_screenshots.py)
    const bool screenshotMode = hasOption(argc, argv, "--screenshots");
    const bool timelineMode = hasOption(argc, argv, "--timeline");
    const bool offscreen = screenshotMode || timelineMode || hasOption(argc, argv, "--offscreen");
    if (offscreen && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    if (offscreen && !qEnvironmentVariableIsSet("QT_QPA_FONTDIR")) {
        // the offscreen platform has no font database of its own: it reads the fonts of Windows
        qputenv("QT_QPA_FONTDIR", qEnvironmentVariable("WINDIR", "C:/Windows").toLocal8Bit() + "/Fonts");
    }
    if (screenshotMode && !qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) {
        qputenv("QT_SCALE_FACTOR", "2");  // print quality
    }
    QApplication application(argc, argv);
    QApplication::setOrganizationName("VirtualCrew");
    QApplication::setApplicationName("VirtualCrew");
    QApplication::setWindowIcon(vc::ui::appIcon());

    QCommandLineParser parser;
    parser.setApplicationDescription("Virtual Crew testbench: simulated aircraft with a control panel");
    parser.addHelpOption();
    parser.addOption({"voices", "Folder of the voices (<lang>/male/, <lang>/female/).", "dir"});
    parser.addOption({"offscreen", "No window: serves the web panel only, muted, with temporary settings."});
    parser.addOption({"screenshots", "Writes the screenshots of the user manual into the folder and quits.", "dir"});
    parser.addOption({"timeline", "Flies a whole flight in simulated time and writes its timeline (Markdown).", "file"});
    parser.addOption({"night", "Timeline: night flight (E:TIME OF DAY 3)."});
    parser.addOption({"ssr", "Timeline: SSR policy of the module, vatsim (default) or ivao.", "policy", "vatsim"});
    parser.addOption({"no-cabin", "Timeline: the setting \"Cabin crew\" off (to compare with the flight with the cabin crew)."});
    parser.addOption({"no-dispatcher", "Timeline: fly without the dispatcher and the load sheet."});
    parser.addOption({"last-flight", "Timeline: last flight of the day (the aircraft is secured)."});
    parser.process(application);
    const QString voicesDir = parser.isSet("voices") ? parser.value("voices") : QStringLiteral(VC_VOICES_DIR);

    if (parser.isSet("timeline")) {
        const QString policy = parser.value("ssr").toLower();
        if (policy != "vatsim" && policy != "ivao") {
            std::fprintf(stderr, "--ssr must be vatsim or ivao\n");
            return 2;
        }
        vc::testbench::TimelineOptions options;
        options.file = parser.value("timeline");
        options.night = parser.isSet("night");
        options.ivao = policy == "ivao";
        options.lastFlight = parser.isSet("last-flight");
        options.cabinCrew = !parser.isSet("no-cabin");
        options.dispatcher = !parser.isSet("no-dispatcher");
        options.voicesDir = voicesDir;
        return vc::testbench::runTimeline(options);
    }

    vc::infra::SteadyClock clock;
    vc::testbench::SimulatedAircraft simulator;
    vc::testbench::FlightScenario scenario(simulator);
    vc::infra::QtVoicePlayer voices(voicesDir);
    // the offscreen modes never touch the settings of the user
    QTemporaryDir temporarySettings;
    vc::infra::JsonSettingsRepository settings(offscreen ? temporarySettings.filePath("testbench-settings.json")
                                                         : settingsPath());

    vc::app::AircraftRegistry registry;
    registry.add(std::make_unique<vc::b38m::B38mModule>());

    vc::infra::WindowsButtonInput buttons;
    vc::infra::JoystickCapture controllerCapture;

    vc::app::CrewSession session(simulator, voices, settings, clock, registry, &buttons);

    if (offscreen && !screenshotMode) {
        voices.setVolume(0.0);  // web panel mode: the crew is driven by requests and must not be heard
    }
    vc::infra::WebPanelServer webPanel(session, session);
    if (!screenshotMode && !webPanel.listen(WEB_PANEL_PORT)) {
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
        vc::ui::MainWindow window(session, session, nullptr, voices.availableLanguages(), &controllerCapture);
        window.setWindowTitle(QStringLiteral("Virtual Crew — Testbench"));
        session.setWindowRequestObserver(&window);
        vc::testbench::ControlPanel panel(simulator, scenario);
        QObject::connect(&panel, &vc::testbench::ControlPanel::closeRequested, &window, &vc::ui::MainWindow::quit);

        if (screenshotMode) {
            const QString folder = parser.value("screenshots");
            QTimer::singleShot(0, [&] {
                const QString error = vc::testbench::captureScreenshots(folder, session, voices, window,
                                                                         voices.availableLanguages());
                QFile result(QDir(folder).filePath(QStringLiteral("result.txt")));
                if (result.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    result.write(error.isEmpty() ? QByteArray("ok") : error.toUtf8());
                }
                QApplication::exit(error.isEmpty() ? 0 : 1);
            });
        } else if (!offscreen) {
            window.show();
            panel.show();
        }
        exitCode = QApplication::exec();
        ticker.stop();
        session.setWindowRequestObserver(nullptr);
    }
    return exitCode;
}
