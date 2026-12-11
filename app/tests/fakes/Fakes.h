#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "application/ports/ButtonInputPort.h"
#include "application/ports/Clock.h"
#include "application/ports/SettingsRepository.h"
#include "application/ports/SimulatorPort.h"
#include "application/ports/VoicePort.h"
#include "domain/VariableReader.h"

namespace vc::test {

/** A simulator whose variables are set by the test */
class FakeSimulator final : public app::SimulatorPort {
public:
    void poll() override {}
    [[nodiscard]] app::ConnectionState connectionState() const override { return connection; }
    [[nodiscard]] std::optional<app::AircraftIdentity> aircraft() const override { return identity; }
    [[nodiscard]] bool simulationRunning() const override { return running; }
    void subscribe(const std::vector<app::VariableSpec>& variables) override { subscriptions = variables; }
    [[nodiscard]] const domain::VariableReader& variables() const override { return state; }
    void execute(const domain::CockpitActions& actions) override {
        executed.insert(executed.end(), actions.begin(), actions.end());
    }
    void bindButtons(const app::ButtonBinding& primary, const app::ButtonBinding& secondary) override {
        primaryBinding = primary;
        secondaryBinding = secondary;
    }
    [[nodiscard]] std::optional<std::vector<std::string>> missingInputEvents(
        const std::vector<std::string>& names) const override {
        if (!inputEvents) {
            return std::nullopt;
        }
        std::vector<std::string> missing;
        for (const auto& name : names) {
            const std::string bare = name.starts_with("B:") ? name.substr(2) : name;
            if (std::find(inputEvents->begin(), inputEvents->end(), bare) == inputEvents->end()) {
                missing.push_back(bare);
            }
        }
        return missing;
    }
    std::vector<app::SimulatorRequest> takeRequests() override {
        auto taken = std::move(requests);
        requests.clear();
        return taken;
    }

    void set(std::string_view name, double value) { state.set(name, value); }

    app::ConnectionState connection = app::ConnectionState::Connected;
    std::optional<app::AircraftIdentity> identity;
    bool running = true;
    domain::VariableSnapshot state;
    std::vector<app::VariableSpec> subscriptions;
    domain::CockpitActions executed;
    app::ButtonBinding primaryBinding;
    app::ButtonBinding secondaryBinding;
    std::vector<app::SimulatorRequest> requests;
    /** Names of the input events of the aircraft; nullopt: not enumerated yet */
    std::optional<std::vector<std::string>> inputEvents;
};

/** Keyboard / controller buttons pressed by the test */
class FakeButtonInput final : public app::ButtonInputPort {
public:
    void bind(const app::ButtonBinding& primary, const app::ButtonBinding& secondary, std::string_view primary_note = {},
              std::string_view secondary_note = {}) override {
        primaryBinding = primary;
        secondaryBinding = secondary;
        primaryNote = primary_note;
        secondaryNote = secondary_note;
        ++binds;
    }
    [[nodiscard]] std::vector<app::SimulatorRequest> takeRequests() override {
        auto taken = std::move(requests);
        requests.clear();
        return taken;
    }

    app::ButtonBinding primaryBinding;
    app::ButtonBinding secondaryBinding;
    std::string primaryNote;
    std::string secondaryNote;
    int binds = 0;
    std::vector<app::SimulatorRequest> requests;
};

/** Records the phrases played; every phrase lasts one second (`durations` sets the duration of some phrases) */
class FakeVoices final : public app::VoicePort {
public:
    void play(const std::string& voice, const domain::PhraseId& phrase) override {
        played.push_back(voice + ":" + phrase);
    }
    void playCabin(const std::string& voice, const domain::PhraseId& phrase) override {
        playedCabin.push_back(voice + ":" + phrase);
    }
    [[nodiscard]] std::optional<int> durationMs(const std::string&, const domain::PhraseId& phrase) const override {
        const auto it = durations.find(phrase);
        return it != durations.end() ? it->second : 1000;
    }
    void stop() override { ++stops; }
    void setVolume(double value) override { volume = value; }
    void setCabinVolume(double value) override { cabinVolume = value; }
    void setLanguage(const std::string& value) override { language = value; }
    [[nodiscard]] std::optional<std::string> text(const domain::PhraseId& phrase) const override {
        const auto it = texts.find(phrase);
        return it != texts.end() ? std::optional(it->second) : std::nullopt;
    }
    [[nodiscard]] std::string recognitionLanguage(const domain::PhraseId& phrase) const override {
        const auto it = recognize.find(phrase);
        return it != recognize.end() ? it->second : language;
    }

    std::string language;
    std::vector<std::string> played;
    /** Phrases of the cabin channel, "voice:phrase" */
    std::vector<std::string> playedCabin;
    std::map<std::string, int> durations;
    /** Written text of the phrases the test defines (the log, the voice recognition) */
    std::map<std::string, std::string> texts;
    /** Speech recognition language of the phrases that are not in the language of the catalogue */
    std::map<std::string, std::string> recognize;
    int stops = 0;
    double volume = 1.0;
    double cabinVolume = 0.6;
};

class FakeClock final : public app::Clock {
public:
    [[nodiscard]] domain::TimeMs nowMs() const override { return now; }
    domain::TimeMs now = 0;
};

class MemorySettings final : public app::SettingsRepository {
public:
    [[nodiscard]] app::Settings load() const override { return stored; }
    void save(const app::Settings& settings) override {
        stored = settings;
        ++saves;
    }
    app::Settings stored;
    int saves = 0;
};

/** Phrases of the utterances, "PF:phrase" / "PM:phrase" */
inline std::vector<std::string> phrases(const domain::Utterances& speech) {
    std::vector<std::string> result;
    for (const auto& utterance : speech) {
        result.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
    }
    return result;
}

}  // namespace vc::test
