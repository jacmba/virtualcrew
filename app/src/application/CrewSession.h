#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "application/AircraftRegistry.h"
#include "application/CrewCommands.h"
#include "application/SpeechQueue.h"
#include "application/ports/ButtonInputPort.h"
#include "application/ports/Clock.h"
#include "application/ports/SettingsRepository.h"
#include "application/ports/SimulatorPort.h"
#include "application/ports/VoicePort.h"
#include "domain/Crew.h"

namespace vc::app {

/** Observes the requests of the simulator which are for the UI, e.g. the toolbar button showing the window */
class WindowRequestObserver {
public:
    virtual ~WindowRequestObserver() = default;
    virtual void showWindowRequested() = 0;
};

/**
 * Application service: connects the simulator, detects the aircraft and activates its module, runs the crew at every
 * tick, plays the speech and maintains the read model.
 */
class CrewSession final : public CrewCommands, public CrewQueries {
public:
    static constexpr std::size_t MAX_LOG_ENTRIES = 200;

    CrewSession(SimulatorPort& simulator, VoicePort& voices, SettingsRepository& settingsRepository,
                const Clock& clock, const AircraftRegistry& registry, ButtonInputPort* buttons = nullptr);

    /** Advances the session, to be called about 10 times per second */
    void tick();

    void setWindowRequestObserver(WindowRequestObserver* observer) { windowObserver_ = observer; }

    // CrewCommands
    void pressPrimary() override;
    void pressSecondary() override;
    void startFlight() override;
    void performBriefing(domain::BriefingKind kind, domain::BriefingValues values) override;
    void resetFlight() override;
    void togglePreflightAcceleration() override;
    void previousPhase() override;
    void nextPhase() override;
    void showWindow() override;
    void updateSettings(Settings settings) override;
    void runTestAction(const std::string& id) override;

    // CrewQueries
    [[nodiscard]] const CrewStatusView& status() const override { return status_; }
    [[nodiscard]] const Settings& settings() const override { return settings_; }
    [[nodiscard]] const AircraftRegistry& aircraftModules() const override { return registry_; }
    [[nodiscard]] std::vector<TestAction> testActions() const override;
    [[nodiscard]] std::vector<BriefingField> briefingFields(domain::BriefingKind kind) const override;
    void addObserver(StatusObserver* observer) override;
    void removeObserver(StatusObserver* observer) override;

private:
    /** The state of the aircraft with the options of the active module */
    class AircraftReader final : public domain::VariableReader {
    public:
        AircraftReader(const CrewSession& session) : session_(session) {}
        [[nodiscard]] double read(std::string_view name) const override;

    private:
        const CrewSession& session_;
    };

    void detectAircraft();
    void activate(const AircraftModule* module);
    void bindButtons();
    void handleSimulatorRequests();
    void handleRequest(SimulatorRequest request);
    void runCommands(domain::TimeMs now);
    void process(domain::CrewOutput output);
    void stepPhase(int direction);
    void updateStatus(domain::TimeMs now);
    void log(domain::TimeMs now, LogEntry::Kind kind, std::string text);
    void notify();

    SimulatorPort& simulator_;
    ButtonInputPort* buttons_;
    VoicePort& voices_;
    SettingsRepository& settingsRepository_;
    const Clock& clock_;
    const AircraftRegistry& registry_;

    Settings settings_;
    SpeechQueue speech_;
    AircraftReader reader_;

    std::optional<AircraftIdentity> aircraft_;
    const AircraftModule* module_ = nullptr;
    std::unique_ptr<domain::Crew> crew_;
    ConnectionState lastConnection_ = ConnectionState::Disconnected;

    std::vector<std::function<void(domain::TimeMs)>> pendingCommands_;
    CrewStatusView status_;
    std::vector<StatusObserver*> observers_;
    WindowRequestObserver* windowObserver_ = nullptr;
    /** Last state of the simulation, to log the pauses */
    bool simulationRunning_ = false;
};

}  // namespace vc::app
