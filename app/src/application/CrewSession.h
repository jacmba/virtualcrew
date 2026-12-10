#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "application/AircraftRegistry.h"
#include "application/CrewCommands.h"
#include "application/SpeechQueue.h"
#include "application/VoiceControl.h"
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
    /** The application should close (the simulator exited) */
    virtual void quitRequested() {}
};

/**
 * Application service: connects the simulator, detects the aircraft and activates its module, runs the crew at every
 * tick, plays the speech and maintains the read model.
 */
class CrewSession final : public CrewCommands, public CrewQueries {
public:
    static constexpr std::size_t MAX_LOG_ENTRIES = 200;
    static constexpr domain::TimeMs INPUT_FOCUS_TIMEOUT_MS = 60000;
    static constexpr const char* INPUT_FOCUS_VARIABLE = "L:VCREW_INPUT_FOCUS";
    /**
     * Request to open the load sheet window: a counter that changes at every request (0 when none for a minute). The EFB
     * app and the toolbar panel poll it and open the window of the simulator (see toolbar/README.md).
     */
    static constexpr const char* LOAD_SHEET_REQUEST_VARIABLE = "L:VCREW_LOADSHEET_REQ";
    static constexpr domain::TimeMs LOAD_SHEET_REQUEST_TIMEOUT_MS = 60000;
    /** The microphone stays deaf this long after the speakers fall silent (echo of the room, end of the phrase) */
    static constexpr domain::TimeMs ECHO_TAIL_MS = 300;
    static constexpr std::size_t MAX_CAPTAIN_NAME = 40;

    CrewSession(SimulatorPort& simulator, VoicePort& voices, SettingsRepository& settingsRepository,
                const Clock& clock, const AircraftRegistry& registry, ButtonInputPort* buttons = nullptr);

    /** Advances the session, to be called about 10 times per second */
    void tick();

    void setWindowRequestObserver(WindowRequestObserver* observer) { windowObserver_ = observer; }

    /**
     * Connects the voice recognition (optional): the speech recognizer, the observer of the soft mute button and the
     * diagnostic log. Without a recognizer the Voice recognition mode reports that it is not available.
     */
    void attachVoiceRecognition(SpeechRecognizerPort* recognizer, HoldObserverPort* softMute,
                                DiagnosticLog* log = nullptr);

    // CrewCommands
    void pressPrimary() override;
    void pressSecondary() override;
    void startFlight() override;
    void performBriefing(domain::BriefingKind kind, domain::BriefingValues values) override;
    void resetFlight() override;
    void togglePreflightAcceleration() override;
    void previousPhase() override;
    void nextPhase() override;
    void signLoadSheet(std::string captainName) override;
    void openLoadSheet() override;
    void showWindow() override;
    void setInputFocus(bool focused, bool numeric) override;
    void updateSettings(Settings settings) override;
    void runTestAction(const std::string& id) override;

    // CrewQueries
    [[nodiscard]] const CrewStatusView& status() const override { return status_; }
    [[nodiscard]] const Settings& settings() const override { return settings_; }
    [[nodiscard]] const AircraftRegistry& aircraftModules() const override { return registry_; }
    [[nodiscard]] const std::optional<LoadSheetRecord>& loadSheet() const override { return loadSheet_; }
    [[nodiscard]] std::vector<TestAction> testActions() const override;
    /** The "B:" variables of the active module that are not input events of the aircraft; nullopt if not known yet */
    [[nodiscard]] std::optional<std::vector<std::string>> missingInputEvents() const;
    [[nodiscard]] std::vector<BriefingField> briefingFields(domain::BriefingKind kind) const override;
    [[nodiscard]] std::vector<std::string> audioInputDevices() const override { return voice_.inputDevices(); }
    void addObserver(StatusObserver* observer) override;
    void removeObserver(StatusObserver* observer) override;

private:
    /** The state of the aircraft with the options of the active module */
    class AircraftReader final : public domain::VariableReader {
    public:
        AircraftReader(const CrewSession& session) : session_(session) {}
        [[nodiscard]] double read(std::string_view name) const override;
        [[nodiscard]] std::optional<std::string> text(std::string_view name) const override;

    private:
        const CrewSession& session_;
    };

    void detectAircraft();
    void checkInputEvents(domain::TimeMs now);
    void activate(const AircraftModule* module);
    void bindButtons();
    void handleSimulatorRequests();
    void handleRequest(SimulatorRequest request);
    void runCommands(domain::TimeMs now);
    /** `spokenByUser`: the captain said it himself (voice recognition), his recorded voice is not played */
    void process(domain::CrewOutput output, bool spokenByUser = false);
    void updateVoice(domain::TimeMs now);
    void pressPrimaryByVoice();
    /**
     * A response to a checklist given while the cockpit is still speaking (the challenge being read, the previous
     * response): too early, it would answer the next item. Logged and ignored.
     */
    [[nodiscard]] bool tooEarlyForChecklist(domain::TimeMs now);
    /** What the captain can say now to do what the primary button does, as the text of the phrases */
    [[nodiscard]] std::vector<std::string> voicePrimaryPhrases(domain::TimeMs now) const;
    void stepPhase(int direction);
    void updateStatus(domain::TimeMs now);
    void log(domain::TimeMs now, LogEntry::Kind kind, std::string text);
    void notify();
    void writeInputFocus(int value, domain::TimeMs now);
    void requestLoadSheetWindow(domain::TimeMs now);
    void clearLoadSheet();
    void updateLoadSheet(domain::TimeMs now);

    SimulatorPort& simulator_;
    ButtonInputPort* buttons_;
    VoicePort& voices_;
    SettingsRepository& settingsRepository_;
    const Clock& clock_;
    const AircraftRegistry& registry_;

    Settings settings_;
    SpeechQueue speech_;
    VoiceControl voice_;
    DiagnosticLog* diagnostics_ = nullptr;
    AircraftReader reader_;

    std::optional<AircraftIdentity> aircraft_;
    const AircraftModule* module_ = nullptr;
    std::unique_ptr<domain::Crew> crew_;
    ConnectionState lastConnection_ = ConnectionState::Disconnected;

    std::vector<std::function<void(domain::TimeMs)>> pendingCommands_;
    CrewStatusView status_;
    std::vector<StatusObserver*> observers_;
    WindowRequestObserver* windowObserver_ = nullptr;
    /** Last time something was heard through the speakers (cockpit or cabin), for the echo tail of the microphone */
    std::optional<domain::TimeMs> lastAudibleMs_;
    /** Last state of the simulation, to log the pauses */
    bool simulationRunning_ = false;
    /** The input events of the module were compared with the aircraft's (logged once per activation) */
    bool inputEventsChecked_ = false;
    /** Value of L:VCREW_INPUT_FOCUS last written (0 none, 1 text, 2 numeric) and when */
    int inputFocus_ = 0;
    domain::TimeMs inputFocusMs_ = 0;

    /** The load sheet the dispatcher brings: kept until he starts to speak, then delivered */
    std::optional<domain::LoadSheet> incomingLoadSheet_;
    std::optional<LoadSheetRecord> loadSheet_;
    /** When the dispatcher thanks the captain for his signature */
    std::optional<domain::TimeMs> thanksAt_;
    int loadSheetRequest_ = 0;
    bool loadSheetRequestActive_ = false;
    domain::TimeMs loadSheetRequestMs_ = 0;
};

}  // namespace vc::app
