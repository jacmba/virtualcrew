#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <QElapsedTimer>
#include <QString>
#include <QStringList>

#include "InputEventRegistry.h"
#include "application/ports/ProbePort.h"
#include "application/ports/SimulatorPort.h"

namespace vc::infra {

/**
 * SimulatorPort on top of SimConnect (MSFS 2024 SDK). Everything runs on the thread which calls poll(): there is no
 * window handle and no thread, the messages are pulled with SimConnect_GetNextDispatch. Also implements the probe port
 * (diagnostic reading of arbitrary variables, independent of the variables of the crew).
 */
class SimConnectSimulator final : public app::SimulatorPort, public app::ProbePort {
public:
    SimConnectSimulator();
    ~SimConnectSimulator() override;
    SimConnectSimulator(const SimConnectSimulator&) = delete;
    SimConnectSimulator& operator=(const SimConnectSimulator&) = delete;

    // --- app::SimulatorPort ---
    void poll() override;
    [[nodiscard]] app::ConnectionState connectionState() const override { return state_; }
    [[nodiscard]] std::optional<app::AircraftIdentity> aircraft() const override;
    [[nodiscard]] bool simulationRunning() const override;
    void subscribe(const std::vector<app::VariableSpec>& variables) override;
    [[nodiscard]] const domain::VariableReader& variables() const override { return values_; }
    void execute(const domain::CockpitActions& actions) override;
    void bindButtons(const app::ButtonBinding& primary, const app::ButtonBinding& secondary) override;
    std::vector<app::SimulatorRequest> takeRequests() override;

    // --- app::ProbePort ---
    void probeSubscribe(const std::vector<app::VariableSpec>& variables) override;
    [[nodiscard]] const domain::VariableReader& probeValues() const override { return probeValues_; }
    std::vector<std::string> takeProbeProblems() override;

    // --- Diagnostics ---
    /** Writes the input events of the loaded aircraft (name, hash, type, value) sorted by name; false if none known. header: extra comment lines at the top */
    bool dumpInputEvents(const QString& filePath, const QStringList& header = {}) const;
    [[nodiscard]] QStringList inputEventNames() const { return inputEvents_.names(); }
    [[nodiscard]] std::optional<std::vector<std::string>> missingInputEvents(
        const std::vector<std::string>& names) const override;

private:
    /** Why an input event is read: Delayed and Periodic reads log a cache value which was stale (Immediate: at subscribe time) */
    enum class ReadSource { Immediate, Delayed, Periodic };

    /** A crew button (primary or secondary) bound to a local variable */
    struct VariableButton {
        std::string variable;  // "L:NAME", empty if not bound
        app::SimulatorRequest request = app::SimulatorRequest::PrimaryButton;
        unsigned defineId = 0;
        unsigned requestId = 0;
    };

    // Connection
    void tryConnect();
    void setupConnection();
    void closeConnection();
    void dispatchAll();
    void dispatch(const void* message);

    // Message handlers (the message is a SIMCONNECT_RECV*, kept opaque to keep SimConnect.h out of this header)
    void onException(const void* message);
    void onEvent(const void* message);
    void onSystemState(const void* message);
    void onSimObjectData(const void* message);
    void onEnumerateInputEvents(const void* message);
    void onInputEventValue(std::uint64_t hash, std::uint32_t type, const void* value, ReadSource source = ReadSource::Immediate);

    // State
    void setInFlight(bool inFlight);
    void onAircraftLoaded();
    void updateIdentity(const app::AircraftIdentity& identity);

    // Requests to the simulator
    void applyVariableSubscription();
    /** (Re)creates the data definitions of the probe: the "L:" variables in chunks, each "A:" variable on its own so a rejected one breaks nothing else */
    void applyProbe();
    void clearProbe();
    void onProbeData(const void* message);
    void onProbeException(unsigned long sendId, unsigned long exception);
    void applyInputEventSubscriptions();
    /** Asks for the current value of an input event; the answer goes through pendingGets_ */
    void requestInputEvent(std::uint64_t hash, ReadSource source);
    /** Re-reads an input event ~1 s after a SetInputEvent (the simulator may apply it on a later frame); one per hash */
    void scheduleReadBack(std::uint64_t hash);
    /** Runs the delayed read backs and the periodic refresh which are due */
    void serviceInputEventReads();
    void clearInputEventReads();
    void warnMissingInputEvent(const std::string& name);
    void enumerateInputEvents();
    void applyBindings();
    void bindVariableButton(VariableButton& button, const app::ButtonBinding& binding);
    void resetInputEventValues();
    unsigned clientEventId(const std::string& name);
    void executeAction(const domain::CockpitAction& action);

    void* handle_ = nullptr;
    app::ConnectionState state_ = app::ConnectionState::Disconnected;
    QElapsedTimer retryTimer_;
    bool loggedOpenFailure_ = false;

    // Flight
    bool inFlight_ = false;
    /** Pause_EX1 flags, diagnostic: MSFS does not always send the end of a pause */
    bool paused_ = false;
    /**
     * The simulation runs while its time advances (ABSOLUTE TIME, sampled every frame): stopped by any pause, also when
     * the pause events are missing. Fallback on the pause events until the time is received.
     */
    std::optional<double> simTime_;
    QElapsedTimer simTimeAdvanced_;
    std::optional<app::AircraftIdentity> identity_;

    // Subscriptions
    std::vector<app::VariableSpec> specs_;
    std::vector<std::string> dataNames_;  // names of the specs in the current data definition, in order
    std::vector<std::string> textNames_;  // names of the text variables of the current definition, in order
    std::vector<std::string> inputNames_; // "B:" specs, without the prefix
    unsigned varsDefineId_ = 0;            // alternates between two ids so stale messages are recognised
    domain::VariableSnapshot values_;

    // Probe (diagnostic)
    struct ProbeChunk {
        unsigned id = 0;  // data definition id and request id
        std::vector<std::string> names;
        std::vector<unsigned long> sendIds;  // packets which may raise an exception for this chunk
    };
    std::vector<app::VariableSpec> probeSpecs_;
    std::vector<ProbeChunk> probeChunks_;
    domain::VariableSnapshot probeValues_;
    std::vector<std::string> probeProblems_;
    unsigned nextProbeId_ = 0;

    // Input events
    InputEventRegistry inputEvents_;
    bool inputEventsComplete_ = false;       // the whole enumeration was received
    std::set<std::string> warnedMissing_;    // input events reported as missing, once per name
    QElapsedTimer enumerateTimer_;
    std::set<std::uint64_t> subscribedInputs_;
    /** An outstanding SimConnect_GetInputEvent */
    struct PendingGet {
        std::uint64_t hash = 0;
        ReadSource source = ReadSource::Immediate;
    };
    struct DelayedRead {
        std::uint64_t hash = 0;
        std::chrono::steady_clock::time_point due;
    };
    std::unordered_map<unsigned, PendingGet> pendingGets_;  // GetInputEvent request id -> request
    unsigned nextGetRequest_ = 0;
    std::vector<DelayedRead> delayedReads_;  // read backs after SetInputEvent, one per hash
    QElapsedTimer refreshTimer_;             // last periodic refresh
    unsigned refreshOutstanding_ = 0;        // periodic reads not answered yet
    unsigned refreshDifferences_ = 0;        // differences found (logged up to a limit)

    // Actions
    std::unordered_map<std::string, unsigned> clientEvents_;  // event name -> client event id (this connection)
    std::unordered_map<std::string, unsigned> setDefines_;    // "L:"/"A:" variable -> definition id for writing
    unsigned nextClientEvent_ = 0;
    unsigned nextSetDefine_ = 0;

    // Buttons
    app::ButtonBinding primaryBinding_;
    app::ButtonBinding secondaryBinding_;
    std::unordered_map<unsigned, app::SimulatorRequest> eventRequests_;  // client event id -> request
    std::vector<unsigned> groupEvents_;                                  // events currently in the notification group
    VariableButton primaryVariable_;
    VariableButton secondaryVariable_;
    std::vector<app::SimulatorRequest> requests_;
};

}  // namespace vc::infra
