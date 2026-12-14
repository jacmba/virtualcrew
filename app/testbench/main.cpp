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
#include "FenixAircraft.h"
#include "FlightScenario.h"
#include "ListenMode.h"
#include "ScreenshotMode.h"
#include "SimulatedAircraft.h"
#include "TimelineMode.h"
#include "aircraft/a32x/A32xModule.h"
#include "aircraft/b38m/B38mModule.h"
#include "application/AircraftRegistry.h"
#include "application/CrewSession.h"
#include "infrastructure/audio/QtVoicePlayer.h"
#include "infrastructure/clock/SteadyClock.h"
#include "infrastructure/input/JoystickCapture.h"
#include "infrastructure/input/WindowsButtonInput.h"
#include "infrastructure/input/WindowsHoldObserver.h"
#include "infrastructure/logging/QtDiagnosticLog.h"
#include "infrastructure/persistence/JsonSettingsRepository.h"
#include "infrastructure/speech/VoskRecognizer.h"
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

namespace vc::testbench {

/** The simulated aircraft of the interactive testbench: a parked, cold and dark Fenix A320 or 737 MAX */
void applyAircraft(SimulatedAircraft& simulator, FlightScenario& scenario, bool fenix) {
    scenario.setAirframe(fenix ? FlightScenario::Airframe::A320 : FlightScenario::Airframe::B38m);
    if (fenix) {
        simulator.setPreset(SimulatedAircraft::PRESET_FENIX_A320);
        initializeParkedFenix(simulator);
    } else {
        simulator.setPreset(SimulatedAircraft::PRESET_B38M);
        initializeParkedAircraft(simulator, false);
    }
}

}  // namespace vc::testbench

int main(int argc, char* argv[]) {
    // --offscreen / --screenshots: no window on the desktop (used by docs/manual/capture_screenshots.py)
    const bool screenshotMode = hasOption(argc, argv, "--screenshots");
    const bool timelineMode = hasOption(argc, argv, "--timeline");
    // speech recognition evaluation: console output, no window
    const bool listenMode = hasOption(argc, argv, "--listen") || hasOption(argc, argv, "--listen-file") || hasOption(argc, argv, "--order") ||
                            hasOption(argc, argv, "--list-devices");
    if (listenMode) {
        vc::testbench::attachConsole();
    }
    const bool offscreen = screenshotMode || timelineMode || listenMode || hasOption(argc, argv, "--offscreen");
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
    parser.addOption({"go-around", "Timeline: the captain calls one go-around on the short final (gear down), then lands at the second approach."});
    parser.addOption({"listen", "Speech recognition: listens to the microphone and prints every recognition (Ctrl+C quits)."});
    parser.addOption({"listen-file", "Speech recognition: recognizes a WAV file and prints the result and timing.", "wav"});
    parser.addOption({"order", "Autopilot orders by voice: what the parser makes of the given words (e.g. \"heading two seven zero\"), its readback and whether the recognizer grammar offers them. Use with --language.", "words"});
    parser.addOption({"dictation", "Speech recognition: with --listen-file, free dictation as in a spoken briefing, and what the briefing parser understands."});
    parser.addOption({"aircraft", "Aircraft module: b38m (Boeing 737 MAX 8, default) or a32x (Fenix A320). Selects the simulated aircraft of the timeline and of the interactive testbench, and the briefing parser of --dictation.", "module", "b38m"});
    parser.addOption({"device", "Speech recognition: audio input device by name (default: the system default).", "name"});
    parser.addOption({"language", "Speech recognition: voice language, en (default) or es.", "code", "en"});
    parser.addOption({"expect", "Speech recognition: the phrases to listen for instead of the test grammar, separated by ';', each one with the language of its model, e.g. \"en:up and off;es:tren arriba\".", "phrases"});
    parser.addOption({"lead-ms", "Speech recognition: with --listen-file, milliseconds of silence before the audio (default 1000).", "ms", "1000"});
    parser.addOption({"list-devices", "Speech recognition: lists the audio input devices."});
    parser.process(application);
    const QString voicesDir = parser.isSet("voices") ? parser.value("voices") : QStringLiteral(VC_VOICES_DIR);

    if (listenMode) {
        if (parser.isSet("list-devices")) {
            return vc::testbench::runListDevices();
        }
        vc::testbench::ListenOptions options;
        options.voicesDir = voicesDir;
        if (parser.isSet("order")) {
            options.order = parser.value("order");
            options.language = parser.value("language");
            return vc::testbench::runOrder(options);
        }
        options.device = parser.value("device");
        options.language = parser.value("language");
        options.expect = parser.value("expect");
        options.leadMs = parser.value("lead-ms").toInt();
        if (parser.isSet("listen-file")) {
            options.file = parser.value("listen-file");
            options.dictation = parser.isSet("dictation");
            options.aircraft = parser.value("aircraft");
            return vc::testbench::runListenFile(options);
        }
        return vc::testbench::runListen(options);
    }

    const QString aircraftModule = parser.value("aircraft").toLower();
    if (aircraftModule != "b38m" && aircraftModule != "a32x") {
        std::fprintf(stderr, "--aircraft must be b38m or a32x\n");
        return 2;
    }
    const bool fenix = aircraftModule == "a32x";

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
        options.goAround = parser.isSet("go-around");
        options.cabinCrew = !parser.isSet("no-cabin");
        options.dispatcher = !parser.isSet("no-dispatcher");
        options.voicesDir = voicesDir;
        options.aircraft = aircraftModule;
        return vc::testbench::runTimeline(options);
    }

    vc::infra::SteadyClock clock;
    vc::testbench::SimulatedAircraft simulator;
    vc::testbench::FlightScenario scenario(simulator);
    // a parked, cold and dark 737 as in the timeline (several switches are 0 ON, the start switches 0 GND), and the
    // engines start when the first officer sets their switch to GND on the order of the captain
    // (or a cold and dark Fenix A320 with --aircraft a32x: its engines start with ENG MODE and the masters)
    vc::testbench::applyAircraft(simulator, scenario, fenix);
    scenario.setEngineStartFollowsSwitches(true);
    // the aircraft selector of the panel loads the cold and dark aircraft of the choice
    QObject::connect(&simulator, &vc::testbench::SimulatedAircraft::aircraftChanged, [&] {
        const int preset = simulator.presetIndex();
        if (preset == vc::testbench::SimulatedAircraft::PRESET_FENIX_A320 ||
            preset == vc::testbench::SimulatedAircraft::PRESET_B38M) {
            vc::testbench::applyAircraft(simulator, scenario, preset == vc::testbench::SimulatedAircraft::PRESET_FENIX_A320);
            scenario.start(vc::testbench::FlightScenario::Step::Parked);
        }
    });
    // the taxi in lasts until the captain parks (button of the panel), not a fixed time that would cut the engines off
    // in the middle of the after landing flow
    scenario.setHold(vc::testbench::FlightScenario::Step::TaxiIn, true);
    vc::infra::QtVoicePlayer voices(voicesDir);
    // the offscreen modes never touch the settings of the user
    QTemporaryDir temporarySettings;
    vc::infra::JsonSettingsRepository settings(offscreen ? temporarySettings.filePath("testbench-settings.json")
                                                         : settingsPath());

    vc::app::AircraftRegistry registry;
    registry.add(std::make_unique<vc::b38m::B38mModule>());
    auto cabinPanel = std::make_shared<vc::testbench::SimulatedCabinPanel>(simulator);
    registry.add(std::make_unique<vc::a32x::A32xModule>(cabinPanel));

    vc::infra::WindowsButtonInput buttons;
    vc::infra::JoystickCapture controllerCapture;

    // voice recognition (optional engine, see scripts/fetch_vosk.ps1); they outlive the session that uses them
    vc::infra::VoskRecognizer recognizer(vc::infra::defaultVoskLocations());
    vc::infra::WindowsHoldObserver softMute;
    vc::infra::QtDiagnosticLog diagnostics;

    vc::app::CrewSession session(simulator, voices, settings, clock, registry, &buttons);
    session.attachVoiceRecognition(&recognizer, &softMute, &diagnostics);
    session.attachVirtualPurser(cabinPanel.get(), "a32x");  // the simulated Virtual Purser of the Fenix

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
        session.shutdown();
        session.setWindowRequestObserver(nullptr);
    }
    return exitCode;
}
