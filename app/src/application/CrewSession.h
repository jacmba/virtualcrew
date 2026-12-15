#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "application/AircraftRegistry.h"
#include "application/CrewCommands.h"
#include "application/SpeechQueue.h"
#include "application/VirtualPurserControl.h"
#include "application/VoiceControl.h"
#include "application/ports/ButtonInputPort.h"
#include "application/ports/FlightPlanPort.h"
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
    /** The load sheet waits this long for a flight plan being fetched, then it is brought without it */
    static constexpr domain::TimeMs FLIGHT_PLAN_WAIT_MS = 2500;
    /** A spoken briefing is dropped after this long without a word of the captain */
    static constexpr domain::TimeMs BRIEFING_TIMEOUT_MS = 180000;
    /** The panel is looked at again this long after the knobs of a spoken order, to correct what they missed */
    static constexpr domain::TimeMs AUTOFLIGHT_SETTLE_MS = 1500;
    /** The orders of the panel are listened for when the crew has been idle this long (nothing else is expected) */
    static constexpr domain::TimeMs AUTOFLIGHT_IDLE_MS = 1500;
    static constexpr int AUTOFLIGHT_MAX_CORRECTIONS = 2;

    CrewSession(SimulatorPort& simulator, VoicePort& voices, SettingsRepository& settingsRepository,
                const Clock& clock, const AircraftRegistry& registry, ButtonInputPort* buttons = nullptr);

    /** Advances the session, to be called about 10 times per second */
    void tick();

    /**
     * Connects the source of the flight plan (optional, e.g. SimBrief): fetched when a flight starts, if the setting
     * "SimBrief username" is not empty. It completes the load sheet (trip fuel, landing weight, registration...).
     */
    void attachFlightPlan(FlightPlanPort* port) { flightPlanPort_ = port; }

    void setWindowRequestObserver(WindowRequestObserver* observer) { windowObserver_ = observer; }

    /**
     * The virtual purser of the aircraft of the module `moduleId` (the Fenix): switched off for the session while the cabin
     * crew setting is on and that aircraft is loaded, and put back afterwards (see VirtualPurserControl). Optional.
     */
    void attachVirtualPurser(VirtualPurserPort* port, std::string moduleId);
    /** The application closes: what was switched off in the aircraft is put back (waits a second at most) */
    void shutdown();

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
    void setBriefingDraft(domain::BriefingKind kind, domain::BriefingValues typed) override;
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
    /** The values the briefing was performed with, as stored by the SOP (tests); nullptr if it was not performed */
    [[nodiscard]] const domain::BriefingValues* performedBriefing(domain::BriefingKind kind) const {
        return crew_ ? crew_->briefingValues(kind) : nullptr;
    }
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
    void updateVirtualPurser(domain::TimeMs now);
    void checkInputEvents(domain::TimeMs now);
    void activate(const AircraftModule* module);
    void bindButtons();
    /** Binds the buttons and the soft mute again if the bindings of the active aircraft are not the ones in force */
    void applyAircraftBindings(bool configureVoice = true);
    /** Id of the active aircraft module, empty without one */
    [[nodiscard]] std::string moduleId() const { return module_ != nullptr ? module_->id() : std::string(); }
    void handleSimulatorRequests();
    void handleRequest(SimulatorRequest request);
    void runCommands(domain::TimeMs now);
    /** `spokenByUser`: the captain said it himself (voice recognition), his recorded voice is not played */
    void process(domain::CrewOutput output, bool spokenByUser = false);
    void updateVoice(domain::TimeMs now);
    void pressPrimaryByVoice();

    /** A briefing said aloud by the captain (voice recognition mode), from "are you ready for ..." to "briefing complete" */
    struct SpokenBriefing {
        domain::BriefingKind kind = domain::BriefingKind::Takeoff;
        VoiceStatus::BriefingStage stage = VoiceStatus::BriefingStage::Dictating;
        /** Last time the captain said something or the stage changed: the briefing is dropped after a quiet spell */
        domain::TimeMs lastActivityMs = 0;
        /** Everything heard during the dictation, utterances separated by a space */
        std::string transcript;
    };
    /** The phrases of the autopilot orders the recognizer listens for (of the module and the language), kept until they change */
    [[nodiscard]] const std::vector<RecognizedPhrase>& autoflightPhrases();
    /**
     * The orders of the panel (FCU/MCP) are heard only when nothing else is expected from the captain: no checklist, flow
     * or check running, no response or order expected (what the primary button would do is empty), no briefing being said, not on the
     * takeoff roll, the landing roll or the go-around, and the crew has been that way for AUTOFLIGHT_IDLE_MS. Then their
     * words are not in the grammar, so that they cannot be taken for a response.
     */
    [[nodiscard]] bool autoflightOrdersOpen(domain::TimeMs now, bool somethingExpected);
    /** Airborne after takeoff with the gear selected up (the flaps may still be retracting): the orders are open at once,
     *  whatever the crew is doing, next to the orders of the takeoff flows */
    [[nodiscard]] bool autoflightGearUpWindow() const;
public:
    /** The phases where the orders of the panel are never listened for: no flight, the takeoff roll, the landing, the go-around */
    [[nodiscard]] static bool autoflightPhaseAllowed(domain::FlightPhase phase);

private:
    /** An order of the panel said by the captain: the aircraft sets it, the first officer reads it back */
    void hearAutoflightOrder(const std::string& text, domain::TimeMs now);
    /** The panel shows the value that was ordered? Otherwise the knobs are turned again (twice at most) */
    void checkAutoflight(domain::TimeMs now);
    [[nodiscard]] bool spokenBriefingPossible() const;
    /** The phrases that start a briefing now, empty if none can (and which briefing each one asks for) */
    [[nodiscard]] std::vector<RecognizedPhrase> briefingStartPhrases();
    /**
     * A command of the approach the captain gives by voice without the crew offering it: "go around, flaps" (gear down,
     * until the touchdown), "continue" at the minimums, the orders of the approach out of sequence ("gear down" at any
     * time). What the secondary button and the primary button do in button mode.
     */
    struct VoiceCommand {
        enum class Kind { GoAround, Continue, Order, StartFlight };
        Kind kind = Kind::Order;
        std::string procedure;
        std::string id;
    };
    /** The phrases of the commands possible now (and which command each one is, see voiceCommands_) */
    [[nodiscard]] std::vector<RecognizedPhrase> commandPhrases(domain::TimeMs now);
    void hearCommand(const std::string& text, domain::TimeMs now);
    /** The language the voice recognition works in: the voice language, English if it has no word tables */
    [[nodiscard]] std::string speechLanguage() const;
    void startSpokenBriefing(domain::BriefingKind kind, domain::TimeMs now);
    void hearBriefing(const std::string& text, domain::TimeMs now);
    /** "Any questions": the crew answers, the briefing waits for "briefing complete" */
    void endBriefingDictation(domain::TimeMs now);
    /** "Briefing complete": the briefing is done with the values understood and the defaults of the aircraft */
    void completeSpokenBriefing(domain::TimeMs now);
    /**
     * The values said by the captain minus the ones he typed in the form (`ignored` gets those, as "key value" of what
     * was said): the draft of the form has precedence over the dictation
     */
    [[nodiscard]] domain::BriefingValues spokenWithoutTyped(domain::BriefingKind kind, domain::BriefingValues spoken,
                                                            std::vector<std::string>& ignored) const;
    void cancelSpokenBriefing(domain::TimeMs now, const std::string& reason);
    /**
     * A response to a checklist given while the cockpit is still speaking (the challenge being read, the previous
     * response): too early, it would answer the next item. Logged and ignored.
     */
    [[nodiscard]] bool tooEarlyForChecklist(domain::TimeMs now);
    /** What the captain can say now to do what the primary button does, as text */
    struct VoicePhrases {
        /** The phrases of the crew and "checked": shown as the hint, the main phrase first */
        std::vector<RecognizedPhrase> say;
        /** Other forms with the same effect (number forms, short forms of the item): only in the grammar */
        std::vector<RecognizedPhrase> alsoAccepted;
    };
    [[nodiscard]] VoicePhrases voicePrimaryPhrases(domain::TimeMs now) const;
    void stepPhase(int direction);
    void updateStatus(domain::TimeMs now);
    void log(domain::TimeMs now, LogEntry::Kind kind, std::string text);
    void notify();
    void writeInputFocus(int value, domain::TimeMs now);
    void requestLoadSheetWindow(domain::TimeMs now);
    void clearLoadSheet();
    void updateLoadSheet(domain::TimeMs now);
    /** Asks the flight plan source for the latest plan of the SimBrief user, if there is one and a source */
    void startFlightPlanFetch(domain::TimeMs now);
    void updateFlightPlan(domain::TimeMs now);
    /** Completes the load sheet waiting to be delivered with the flight plan, if it is usable */
    void completeIncomingSheet(domain::TimeMs now);

    SimulatorPort& simulator_;
    ButtonInputPort* buttons_;
    VoicePort& voices_;
    SettingsRepository& settingsRepository_;
    const Clock& clock_;
    const AircraftRegistry& registry_;

    Settings settings_;
    SpeechQueue speech_;
    VoiceControl voice_;
    /** The bindings in force (general ones with the overrides of the active aircraft) */
    EffectiveBindings bound_;
    std::optional<SpokenBriefing> spokenBriefing_;
    /** The fields of each briefing form typed or chosen by the captain (see CrewCommands::setBriefingDraft) */
    std::map<domain::BriefingKind, domain::BriefingValues> briefingDrafts_;
    /** The form values of the last briefing of each kind that was performed (the form shows them when opened again) */
    std::map<domain::BriefingKind, domain::BriefingValues> briefingPerformed_;
    /** The orders of the panel the recognizer listens for: for this module and language */
    std::vector<RecognizedPhrase> autoflightPhrases_;
    std::string autoflightPhrasesKey_;
    /** The last value order, to look at the panel again after its gestures */
    struct AutoflightCheck {
        domain::AutoflightOrder order;
        domain::TimeMs dueMs = 0;
        int corrections = 0;
    };
    std::optional<AutoflightCheck> autoflightCheck_;
    /** Since when the crew expects nothing from the captain (the orders open after AUTOFLIGHT_IDLE_MS) */
    std::optional<domain::TimeMs> autoflightIdleSince_;
    bool autoflightOpen_ = false;
    /** What the log last said about the orders ("listening", "not listening (why)"): it says it when it changes */
    std::string autoflightState_;
    /** The text of each phrase that asks for a briefing and the briefing it asks for */
    std::vector<std::pair<std::string, domain::BriefingKind>> briefingStartKinds_;
    /** The text of each phrase of a command of the approach and the command */
    std::vector<std::pair<std::string, VoiceCommand>> voiceCommands_;
    DiagnosticLog* diagnostics_ = nullptr;
    std::unique_ptr<VirtualPurserControl> purser_;
    std::string purserModuleId_;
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

    /** Answer of a fetch of the flight plan, shared with the callback of the port (which may come after the session) */
    struct FlightPlanFetch {
        bool done = false;
        FlightPlanResult result;
    };
    FlightPlanPort* flightPlanPort_ = nullptr;
    std::shared_ptr<FlightPlanFetch> flightPlanFetch_;
    /** The plan of this flight and when it arrived (wall clock) */
    std::optional<domain::FlightPlan> flightPlan_;
    long long flightPlanReceivedUnix_ = 0;
    /** The fetch was repeated when the dispatcher was about to come (once per flight) */
    bool flightPlanRetried_ = false;
    /** The speech of the dispatcher, held while the sheet waits for the flight plan */
    struct SheetWait {
        domain::TimeMs deadlineMs = 0;
        std::vector<domain::Utterance> speech;
    };
    std::optional<SheetWait> sheetWait_;
    /** When the dispatcher thanks the captain for his signature */
    std::optional<domain::TimeMs> thanksAt_;
    int loadSheetRequest_ = 0;
    bool loadSheetRequestActive_ = false;
    domain::TimeMs loadSheetRequestMs_ = 0;
};

}  // namespace vc::app
