#pragma once

#include <QString>

namespace vc::testbench {

/** The speech recognition evaluation modes of the testbench: no simulator, no crew, only the recognizer */
struct ListenOptions {
    /** Folder of the voices (the phrases of the test grammar are read from its catalogue) */
    QString voicesDir;
    /** Audio input device by name; empty: the system default */
    QString device;
    /** WAV file for `--listen-file`; empty for the microphone (`--listen`) */
    QString file;
    QString language = QStringLiteral("en");
    /** `--listen-file`: free dictation (the briefing mode) instead of the grammar; prints what the briefing parsers understand */
    bool dictation = false;
};

/** `--listen`: opens the microphone and prints every recognition until Ctrl+C. Needs a QApplication */
int runListen(const ListenOptions& options);

/** `--listen-file`: recognizes a WAV file with the same grammar and prints the results and the timing */
int runListenFile(const ListenOptions& options);

/** `--list-devices`: prints the audio input devices */
int runListDevices();

/** Attaches the console of the parent process to the standard streams (the testbench is a GUI program) */
void attachConsole();

}  // namespace vc::testbench
