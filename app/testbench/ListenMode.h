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
    /** Voice language ("en", "es"): the models and the phrases of the grammar come from it */
    QString language = QStringLiteral("en");
    /**
     * `--expect`: the phrases to listen for instead of the test grammar, separated by ';', each one with the language of
     * its model in front ("en:up and off;es:tren arriba"); without it the language of the voice
     */
    QString expect;
    /** `--listen-file`: silence before the audio, in milliseconds (a microphone is open long before the speech) */
    int leadMs = 1000;
    /** `--listen-file`: free dictation (the briefing mode) instead of the grammar; prints what the briefing parsers understand */
    bool dictation = false;
    /** `--order`: the words of an autopilot order (FCU/MCP) to parse, as the recognizer would have heard them */
    QString order;
    /** `--listen-file --dictation`: the aircraft module whose briefing parser is used ("b38m", "a32x") */
    QString aircraft = QStringLiteral("b38m");
};

/** `--listen`: opens the microphone and prints every recognition until Ctrl+C. Needs a QApplication */
int runListen(const ListenOptions& options);

/** `--order`: what the order parser makes of a text, its readback and whether the grammar offers it. No models needed */
int runOrder(const ListenOptions& options);

/** `--listen-file`: recognizes a WAV file with the same grammar and prints the results and the timing */
int runListenFile(const ListenOptions& options);

/** `--list-devices`: prints the audio input devices */
int runListDevices();

/** Attaches the console of the parent process to the standard streams (the testbench is a GUI program) */
void attachConsole();

}  // namespace vc::testbench
