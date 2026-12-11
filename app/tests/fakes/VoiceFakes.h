#pragma once

#include <functional>
#include <string>
#include <vector>

#include "application/ports/DiagnosticLog.h"
#include "application/ports/HoldObserverPort.h"
#include "application/ports/SpeechRecognizerPort.h"

namespace vc::test {

/** A speech recognizer the test feeds with results */
class FakeSpeechRecognizer final : public app::SpeechRecognizerPort {
public:
    [[nodiscard]] bool available() const override { return isAvailable; }
    [[nodiscard]] std::string unavailableReason() const override { return isAvailable ? "" : "no model"; }
    [[nodiscard]] std::vector<std::string> inputDevices() const override { return {"Microphone", "Headset"}; }
    void setLanguage(const std::string& value) override { language = value; }
    void setGrammar(const std::vector<std::string>& phrases) override {
        grammar = phrases;
        ++grammarChanges;
    }
    void setGrammars(const app::GrammarByLanguage& value) override {
        grammars = value;
        app::SpeechRecognizerPort::setGrammars(value);
    }
    void setDictation(bool value) override {
        dictation = value;
        ++dictationChanges;
    }
    void start(const std::string& inputDevice) override {
        isRunning = true;
        device = inputDevice;
        ++starts;
    }
    void stop() override {
        isRunning = false;
        ++stops;
    }
    [[nodiscard]] bool running() const override { return isRunning; }
    [[nodiscard]] app::MicrophoneProblem microphoneProblem() const override { return problem; }
    void setSuspended(bool value) override { suspended = value; }
    [[nodiscard]] std::vector<app::SpeechResult> takeResults() override {
        auto taken = std::move(results);
        results.clear();
        return taken;
    }

    /** What the engine "heard": confidence 1 unless given, by the model of `language` (empty: the voice language) */
    void hear(const std::string& text, double confidence = 1.0, const std::string& heardBy = {}) {
        app::SpeechResult result;
        result.text = text;
        result.confidence = confidence;
        result.language = heardBy;
        result.unknownWords = text.find("[unk]") != std::string::npos;
        results.push_back(result);
    }

    bool isAvailable = true;
    bool isRunning = false;
    app::MicrophoneProblem problem = app::MicrophoneProblem::None;
    bool suspended = false;
    int starts = 0;
    int stops = 0;
    int grammarChanges = 0;
    bool dictation = false;
    int dictationChanges = 0;
    std::string device;
    std::string language;
    std::vector<std::string> grammar;
    /** The grammar by language of the model */
    app::GrammarByLanguage grammars;
    std::vector<app::SpeechResult> results;
};

/** A push-to-talk key the test holds and releases */
class FakeHoldObserver final : public app::HoldObserverPort {
public:
    void bind(const app::ButtonBinding& value) override { binding = value; }
    [[nodiscard]] bool held() const override { return isHeld; }
    void setHandler(std::function<void(bool)> value) override { handler = std::move(value); }

    void hold(bool value) {
        isHeld = value;
        if (handler) {
            handler(value);
        }
    }

    app::ButtonBinding binding;
    bool isHeld = false;
    std::function<void(bool)> handler;
};

class FakeDiagnosticLog final : public app::DiagnosticLog {
public:
    void info(const std::string& message) override { lines.push_back(message); }
    void warning(const std::string& message) override { lines.push_back("WARNING " + message); }

    [[nodiscard]] bool contains(const std::string& text) const {
        for (const auto& line : lines) {
            if (line.find(text) != std::string::npos) {
                return true;
            }
        }
        return false;
    }

    std::vector<std::string> lines;
};

}  // namespace vc::test
