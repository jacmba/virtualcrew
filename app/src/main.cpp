// Composition root of virtualcrew.exe: wires the adapters to the session and the UI.

#include <memory>

#include <QApplication>
#include <QCommandLineParser>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/b38m/B38mModule.h"
#include "application/AircraftRegistry.h"
#include "application/CrewSession.h"
#include "application/probe/AircraftProbe.h"
#include "infrastructure/audio/QtVoicePlayer.h"
#include "infrastructure/clock/SteadyClock.h"
#include "infrastructure/fenix/FenixGateway.h"
#include "infrastructure/input/JoystickCapture.h"
#include "infrastructure/input/WindowsButtonInput.h"
#include "infrastructure/input/WindowsHoldObserver.h"
#include "infrastructure/logging/FileLog.h"
#include "infrastructure/logging/QtDiagnosticLog.h"
#include "infrastructure/logging/QtProbeLog.h"
#include "infrastructure/persistence/JsonSettingsRepository.h"
#include "infrastructure/simbrief/SimBriefClient.h"
#include "infrastructure/simconnect/SimConnectSimulator.h"
#include "infrastructure/speech/VoskRecognizer.h"
#include "infrastructure/web/WebPanelServer.h"
#include "presentation/MainWindow.h"
#include "presentation/Theme.h"
#include "presentation/TrayIcon.h"

namespace {

constexpr int TICK_MS = 100;
constexpr int PROBE_TICK_MS = 50;

/** Voices: --voices, then <exe>/voices, then the development voice pack */
QString voicesFolder(const QCommandLineParser& parser) {
    if (parser.isSet("voices")) {
        return parser.value("voices");
    }
    const QString bundled = QCoreApplication::applicationDirPath() + "/voices";
    if (QFileInfo(bundled).isDir()) {
        return bundled;
    }
    return QStringLiteral(VC_VOICES_DIR);
}

/** Candidate list of the aircraft probe: <exe>/probe/fenix-a32x.txt, then the source tree (development) */
QString probeCandidateFile() {
    const QString bundled = QCoreApplication::applicationDirPath() + "/probe/fenix-a32x.txt";
    if (QFileInfo::exists(bundled)) {
        return bundled;
    }
    return QDir(QStringLiteral(VC_PROBE_DIR)).filePath("fenix-a32x.txt");
}

}  // namespace

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    QApplication::setOrganizationName("VirtualCrew");
    QApplication::setApplicationName("VirtualCrew");
    QApplication::setWindowIcon(vc::ui::appIcon());
    QApplication::setQuitOnLastWindowClosed(false);  // lives in the tray

    QCommandLineParser parser;
    parser.setApplicationDescription("Virtual crew for Microsoft Flight Simulator 2024");
    parser.addHelpOption();
    parser.addOption({"voices", "Folder of the voices (<lang>/male/, <lang>/female/).", "dir"});
    parser.addOption({"minimized", "Start in the tray (used when started with the simulator)."});
    parser.process(application);

    // one instance: the simulator starts it, the user may start it too
    QLockFile lock(QDir::temp().absoluteFilePath("virtualcrew.lock"));
    if (!lock.tryLock(100)) {
        return 0;
    }
    vc::infra::installFileLog();  // after the lock: a second instance must not rotate the log of the first

    vc::infra::SteadyClock clock;
    vc::infra::SimConnectSimulator simulator;
    vc::infra::QtVoicePlayer voices(voicesFolder(parser));
    vc::infra::JsonSettingsRepository settings(vc::infra::JsonSettingsRepository::defaultPath());

    vc::app::AircraftRegistry registry;
    registry.add(std::make_unique<vc::b38m::B38mModule>());
    // the FAP of the Fenix (its GraphQL gateway) for the CABIN READY of the flight attendant: only the A32X gets it
    auto fenixGateway = std::make_shared<vc::infra::FenixGateway>();
    registry.add(std::make_unique<vc::a32x::A32xModule>(fenixGateway));

    vc::infra::WindowsButtonInput buttons;
    vc::infra::JoystickCapture controllerCapture;

    // voice recognition (optional engine, see scripts/fetch_vosk.ps1); they outlive the session that uses them
    vc::infra::VoskRecognizer recognizer(vc::infra::defaultVoskLocations());
    vc::infra::WindowsHoldObserver softMute;
    vc::infra::QtDiagnosticLog diagnostics;

    vc::app::CrewSession session(simulator, voices, settings, clock, registry, &buttons);
    session.attachVoiceRecognition(&recognizer, &softMute, &diagnostics);
    // the Virtual Purser of the Fenix is switched off (this session only) while our cabin crew is on, and restored afterwards
    session.attachVirtualPurser(fenixGateway.get(), "a32x");

    // the latest SimBrief OFP completes the load sheet (only when the setting "SimBrief username" is filled in)
    vc::infra::SimBriefClient simbrief;
    session.attachFlightPlan(&simbrief);

    // diagnostic "Probe aircraft variables": reads any variable of any aircraft, independent of the crew
    vc::infra::QtProbeLog probeLog;
    vc::app::AircraftProbe probe(simulator, simulator, probeLog, diagnostics, clock);

    vc::infra::WebPanelServer webPanel(session, session);
    if (!webPanel.listen()) {
        qWarning("The web panel of the toolbar could not listen on port %d", vc::infra::WebPanelServer::kDefaultPort);
    }

    QTimer ticker;
    QObject::connect(&ticker, &QTimer::timeout, [&session] { session.tick(); });
    ticker.start(TICK_MS);
    // the pulses of the write test are timed finer than the crew tick; nothing to do while the probe is off
    QTimer probeTicker;
    QObject::connect(&probeTicker, &QTimer::timeout, [&probe] { probe.tick(); });
    probeTicker.start(PROBE_TICK_MS);

    int exitCode = 0;
    {
        // the UI unregisters from the session when destroyed: it must go before the session
        vc::ui::MainWindow window(session, session, nullptr, voices.availableLanguages(), &controllerCapture);
        session.setWindowRequestObserver(&window);
        window.setProbe(&probe, probeCandidateFile());
        window.setDumpInputEventsHandler([&simulator, &session, &window] {
            const QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/VirtualCrew";
            QDir().mkpath(folder);
            const QString file = folder + "/input-events.txt";
            QStringList header;
            if (const auto missing = session.missingInputEvents()) {
                QString names;
                for (const auto& name : *missing) {
                    names += (names.isEmpty() ? "" : ", ") + QString::fromStdString(name);
                }
                header << (missing->empty() ? QString("All the input events of the module were found")
                                            : "Input events of the module not found in the aircraft: " + names);
            }
            if (simulator.dumpInputEvents(file, header)) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(file));
            } else {
                QMessageBox::information(&window, "Virtual Crew",
                                         "No input events known yet: load the aircraft in a flight first.");
            }
        });

        vc::ui::TrayIcon tray(window, session);
        QObject::connect(&tray, &vc::ui::TrayIcon::quitRequested, &window, &vc::ui::MainWindow::quit);
        tray.show();

        // --minimized (exe.xml) or the setting keep the window in the tray
        if (!parser.isSet("minimized") && !session.settings().startMinimized) {
            window.show();
        }
        exitCode = QApplication::exec();
        ticker.stop();
        session.shutdown();  // puts back the Virtual Purser of the Fenix (a second at most)
        probeTicker.stop();
        probe.stop();
        session.setWindowRequestObserver(nullptr);
    }
    return exitCode;
}
