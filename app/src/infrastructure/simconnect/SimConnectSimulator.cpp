#include "SimConnectSimulator.h"

#include <windows.h>
// clang-format off
#include <SimConnect.h>
// clang-format on

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

#include <QDebug>
#include <QSaveFile>
#include <QTextStream>

namespace vc::infra {

namespace {

constexpr qint64 kRetryIntervalMs = 3000;
constexpr qint64 kEnumerateRetryMs = 5000;
// Input events set by us are read back right away and once more after this delay
constexpr auto kReadBackDelay = std::chrono::milliseconds(1000);
// Every subscribed input event is read again at this interval, to catch changes the subscription did not report
constexpr qint64 kRefreshIntervalMs = 5000;
// A refresh whose answers did not arrive in this time is abandoned
constexpr qint64 kRefreshTimeoutMs = 15000;
// Differences found by the refresh which are logged (the rest is silent)
constexpr unsigned kMaxLoggedDifferences = 20;
constexpr const char* kShowEventName = "VirtualCrew.SHOW";
constexpr const char* kClientName = "Virtual Crew";

// Data definitions
enum DefineId : DWORD {
    DefAircraft = 1,
    DefVarsA = 2,
    DefVarsB = 3,
    DefButtonPrimary = 4,
    DefButtonSecondary = 5,
    DefSimTime = 6,
    DefTexts = 7,
    DefSetFirst = 100,
    // Data definitions and requests of the probe share one id space
    ProbeFirst = 100000,
};

// Data requests
enum RequestId : DWORD {
    ReqAircraft = 1,
    ReqVars = 2,
    ReqButtonPrimary = 3,
    ReqButtonSecondary = 4,
    ReqSimState = 5,
    ReqEnumerateInputs = 6,
    ReqSimTime = 7,
    ReqTexts = 8,
    ReqGetInputFirst = 1000,
};

// System events and client events (client event ids share one space)
enum EventId : DWORD {
    EvtSim = 1,
    EvtSimStart,
    EvtSimStop,
    EvtPause,
    EvtAircraftLoaded,
    EvtClientFirst = 100,
};

constexpr DWORD kButtonGroup = 1;

bool succeeded(HRESULT hr, const char* what) {
    if (SUCCEEDED(hr)) {
        return true;
    }
    qWarning("SimConnect: %s failed (0x%08lx)", what, static_cast<unsigned long>(hr));
    return false;
}

bool hasPrefix(const std::string& name, std::string_view prefix) {
    return name.compare(0, prefix.size(), prefix) == 0;
}

std::string stripPrefix(const std::string& name, std::string_view prefix) {
    return hasPrefix(name, prefix) ? name.substr(prefix.size()) : name;
}

/** Name of a variable as SimConnect wants it: simvars ("A:", environment "E:") without prefix, local variables with "L:" */
std::string simConnectName(const std::string& name) {
    return hasPrefix(name, "A:") || hasPrefix(name, "E:") ? name.substr(2) : name;
}

/** Size of a text variable in the data definition (SIMCONNECT_DATATYPE_STRING64) */
constexpr std::size_t kTextSize = 64;

bool isText(const app::VariableSpec& spec) {
    return spec.unit == app::TEXT_UNIT;
}

std::string unitOrNumber(const std::string& unit) {
    return unit.empty() ? std::string("number") : unit;
}

DWORD toDword(double value) {
    if (std::isnan(value)) {
        return 0;
    }
    if (value < 0.0) {
        return static_cast<DWORD>(static_cast<std::int32_t>(std::max(value, -2147483648.0)));
    }
    return static_cast<DWORD>(std::min(value, 4294967295.0));
}

std::string fixedString(const char* data, std::size_t capacity) {
    std::size_t length = 0;
    while (length < capacity && data[length] != '\0') {
        ++length;
    }
    return std::string(data, length);
}

double readDouble(const void* data) {
    double value = 0.0;
    std::memcpy(&value, data, sizeof(value));
    return value;
}

}  // namespace

SimConnectSimulator::SimConnectSimulator()
    : varsDefineId_(DefVarsA), nextClientEvent_(EvtClientFirst), nextSetDefine_(DefSetFirst), nextProbeId_(ProbeFirst) {
    primaryVariable_.request = app::SimulatorRequest::PrimaryButton;
    primaryVariable_.defineId = DefButtonPrimary;
    primaryVariable_.requestId = ReqButtonPrimary;
    secondaryVariable_.request = app::SimulatorRequest::SecondaryButton;
    secondaryVariable_.defineId = DefButtonSecondary;
    secondaryVariable_.requestId = ReqButtonSecondary;
}

SimConnectSimulator::~SimConnectSimulator() {
    closeConnection();
}

// --- Connection -------------------------------------------------------------------------------------------------------

void SimConnectSimulator::poll() {
    if (handle_ == nullptr) {
        tryConnect();
        if (handle_ == nullptr) {
            return;
        }
    }
    dispatchAll();
    // The input events may not be ready right after the aircraft is loaded: ask again until some arrive
    if (handle_ != nullptr && inFlight_ && identity_ && inputEvents_.empty() &&
        (!enumerateTimer_.isValid() || enumerateTimer_.elapsed() >= kEnumerateRetryMs)) {
        enumerateInputEvents();
    }
    serviceInputEventReads();
}

void SimConnectSimulator::tryConnect() {
    if (retryTimer_.isValid() && retryTimer_.elapsed() < kRetryIntervalMs) {
        return;
    }
    retryTimer_.start();
    HANDLE handle = nullptr;
    const HRESULT hr = SimConnect_Open(&handle, kClientName, nullptr, 0, nullptr, 0);
    if (FAILED(hr) || handle == nullptr) {
        if (!loggedOpenFailure_) {
            qWarning("SimConnect: the simulator is not reachable (0x%08lx), retrying every %lld s",
                     static_cast<unsigned long>(hr), kRetryIntervalMs / 1000);
            loggedOpenFailure_ = true;
        }
        state_ = app::ConnectionState::Disconnected;
        return;
    }
    loggedOpenFailure_ = false;
    handle_ = handle;
    state_ = app::ConnectionState::Connecting;
    setupConnection();
}

void SimConnectSimulator::setupConnection() {
    auto* h = static_cast<HANDLE>(handle_);

    // A new connection starts from scratch: the ids of the previous one are gone
    clientEvents_.clear();
    setDefines_.clear();
    eventRequests_.clear();
    groupEvents_.clear();
    subscribedInputs_.clear();
    clearInputEventReads();
    inputEvents_.clear();
    inputEventsComplete_ = false;
    warnedMissing_.clear();
    enumerateTimer_.invalidate();
    nextClientEvent_ = EvtClientFirst;
    nextSetDefine_ = DefSetFirst;
    probeChunks_.clear();  // the ids of the previous connection are gone
    nextProbeId_ = ProbeFirst;
    primaryVariable_.variable.clear();
    secondaryVariable_.variable.clear();
    inFlight_ = false;
    paused_ = false;
    identity_.reset();
    values_ = domain::VariableSnapshot{};

    succeeded(SimConnect_SubscribeToSystemEvent(h, EvtSim, "Sim"), "subscribe Sim");
    succeeded(SimConnect_SubscribeToSystemEvent(h, EvtSimStart, "SimStart"), "subscribe SimStart");
    succeeded(SimConnect_SubscribeToSystemEvent(h, EvtSimStop, "SimStop"), "subscribe SimStop");
    succeeded(SimConnect_SubscribeToSystemEvent(h, EvtPause, "Pause_EX1"), "subscribe Pause_EX1");
    succeeded(SimConnect_SubscribeToSystemEvent(h, EvtAircraftLoaded, "AircraftLoaded"), "subscribe AircraftLoaded");
    // Events are only sent on change: ask for the current state of the simulation
    succeeded(SimConnect_RequestSystemState(h, ReqSimState, "Sim"), "request Sim state");

    // Aircraft identity
    succeeded(SimConnect_AddToDataDefinition(h, DefAircraft, "TITLE", nullptr, SIMCONNECT_DATATYPE_STRING256),
              "define TITLE");
    succeeded(SimConnect_AddToDataDefinition(h, DefAircraft, "ATC MODEL", nullptr, SIMCONNECT_DATATYPE_STRING256),
              "define ATC MODEL");
    succeeded(SimConnect_AddToDataDefinition(h, DefAircraft, "ATC TYPE", nullptr, SIMCONNECT_DATATYPE_STRING256),
              "define ATC TYPE");
    succeeded(SimConnect_RequestDataOnSimObject(h, ReqAircraft, DefAircraft, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                SIMCONNECT_PERIOD_SECOND),
              "request aircraft identity");

    // Time of the simulation: it stops in every kind of pause
    simTime_.reset();
    simTimeAdvanced_.invalidate();
    succeeded(SimConnect_AddToDataDefinition(h, DefSimTime, "ABSOLUTE TIME", "seconds", SIMCONNECT_DATATYPE_FLOAT64),
              "define ABSOLUTE TIME");
    succeeded(SimConnect_RequestDataOnSimObject(h, ReqSimTime, DefSimTime, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                SIMCONNECT_PERIOD_VISUAL_FRAME, SIMCONNECT_DATA_REQUEST_FLAG_CHANGED),
              "request ABSOLUTE TIME");

    applyVariableSubscription();
    applyProbe();
    applyBindings();
}

void SimConnectSimulator::closeConnection() {
    probeChunks_.clear();
    if (handle_ != nullptr) {
        SimConnect_Close(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
    state_ = app::ConnectionState::Disconnected;
    inFlight_ = false;
    paused_ = false;
    identity_.reset();
    inputEvents_.clear();
    inputEventsComplete_ = false;
    warnedMissing_.clear();
    subscribedInputs_.clear();
    clearInputEventReads();
    retryTimer_.start();
}

void SimConnectSimulator::dispatchAll() {
    // A bounded loop: a flood of messages must not freeze the Qt thread
    for (int i = 0; i < 10000 && handle_ != nullptr; ++i) {
        SIMCONNECT_RECV* message = nullptr;
        DWORD size = 0;
        const HRESULT hr = SimConnect_GetNextDispatch(static_cast<HANDLE>(handle_), &message, &size);
        if (FAILED(hr) || message == nullptr) {
            return;
        }
        if (size < sizeof(SIMCONNECT_RECV)) {
            continue;
        }
        dispatch(message);
    }
}

void SimConnectSimulator::dispatch(const void* raw) {
    const auto* message = static_cast<const SIMCONNECT_RECV*>(raw);
    switch (message->dwID) {
        case SIMCONNECT_RECV_ID_OPEN: {
            const auto* open = static_cast<const SIMCONNECT_RECV_OPEN*>(raw);
            state_ = app::ConnectionState::Connected;
            qInfo("SimConnect: connected to %s %lu.%lu", open->szApplicationName,
                  static_cast<unsigned long>(open->dwApplicationVersionMajor),
                  static_cast<unsigned long>(open->dwApplicationVersionMinor));
            break;
        }
        case SIMCONNECT_RECV_ID_QUIT:
            qInfo("SimConnect: the simulator quit");
            closeConnection();
            requests_.push_back(app::SimulatorRequest::SimulatorQuit);
            break;
        case SIMCONNECT_RECV_ID_EXCEPTION:
            onException(raw);
            break;
        case SIMCONNECT_RECV_ID_EVENT:
            onEvent(raw);
            break;
        case SIMCONNECT_RECV_ID_SYSTEM_STATE:
            onSystemState(raw);
            break;
        case SIMCONNECT_RECV_ID_SIMOBJECT_DATA:
            onSimObjectData(raw);
            break;
        case SIMCONNECT_RECV_ID_ENUMERATE_INPUT_EVENTS:
            onEnumerateInputEvents(raw);
            break;
        case SIMCONNECT_RECV_ID_GET_INPUT_EVENT: {
            const auto* m = static_cast<const SIMCONNECT_RECV_GET_INPUT_EVENT*>(raw);
            const auto it = pendingGets_.find(m->dwRequestID);
            if (it != pendingGets_.end()) {  // an unknown request id (stale, other aircraft) is ignored
                const PendingGet request = it->second;
                pendingGets_.erase(it);
                if (request.source == ReadSource::Periodic && refreshOutstanding_ > 0) {
                    --refreshOutstanding_;
                }
                onInputEventValue(request.hash, m->eType, &m->Value, request.source);
            }
            break;
        }
        case SIMCONNECT_RECV_ID_SUBSCRIBE_INPUT_EVENT: {
            const auto* m = static_cast<const SIMCONNECT_RECV_SUBSCRIBE_INPUT_EVENT*>(raw);
            onInputEventValue(m->Hash, m->eType, &m->Value);
            break;
        }
        default:
            break;
    }
}

// --- Message handlers -------------------------------------------------------------------------------------------------

void SimConnectSimulator::onException(const void* raw) {
    const auto* m = static_cast<const SIMCONNECT_RECV_EXCEPTION*>(raw);
    qWarning("SimConnect: exception %lu (send id %lu, parameter %lu)", static_cast<unsigned long>(m->dwException),
             static_cast<unsigned long>(m->dwSendID), static_cast<unsigned long>(m->dwIndex));
    onProbeException(m->dwSendID, m->dwException);
}

void SimConnectSimulator::onEvent(const void* raw) {
    const auto* m = static_cast<const SIMCONNECT_RECV_EVENT*>(raw);
    switch (m->uEventID) {
        case EvtSim:
            setInFlight(m->dwData != 0);
            return;
        case EvtSimStart:
            setInFlight(true);
            return;
        case EvtSimStop:
            setInFlight(false);
            return;
        case EvtPause:
            paused_ = m->dwData != 0;
            qInfo("SimConnect: pause flags %lu", static_cast<unsigned long>(m->dwData));
            return;
        case EvtAircraftLoaded:
            onAircraftLoaded();
            return;
        default:
            break;
    }
    if (const auto it = eventRequests_.find(m->uEventID); it != eventRequests_.end()) {
        requests_.push_back(it->second);
    }
}

void SimConnectSimulator::onSystemState(const void* raw) {
    const auto* m = static_cast<const SIMCONNECT_RECV_SYSTEM_STATE*>(raw);
    if (m->dwRequestID == ReqSimState) {
        setInFlight(m->dwInteger != 0);
    }
}

void SimConnectSimulator::onSimObjectData(const void* raw) {
    const auto* m = static_cast<const SIMCONNECT_RECV_SIMOBJECT_DATA*>(raw);
    const auto* data = reinterpret_cast<const char*>(&m->dwData);
    const std::size_t headerSize = static_cast<std::size_t>(data - static_cast<const char*>(raw));
    const std::size_t available = m->dwSize > headerSize ? m->dwSize - headerSize : 0;

    switch (m->dwRequestID) {
        case ReqSimTime: {
            if (available < sizeof(double)) {
                return;
            }
            double time = 0.0;
            std::memcpy(&time, data, sizeof(double));
            if (!simTime_ || time > *simTime_) {
                simTimeAdvanced_.start();
            }
            simTime_ = time;
            break;
        }
        case ReqAircraft: {
            constexpr std::size_t kString = 256;
            if (available < 3 * kString) {
                return;
            }
            // Definition order: TITLE, ATC MODEL, ATC TYPE
            app::AircraftIdentity identity;
            identity.title = fixedString(data, kString);
            identity.atcModel = fixedString(data + kString, kString);
            identity.atcType = fixedString(data + 2 * kString, kString);
            updateIdentity(identity);
            break;
        }
        case ReqTexts: {
            if (m->dwDefineID != DefTexts || m->dwDefineCount != textNames_.size() ||
                available < textNames_.size() * kTextSize) {
                return;
            }
            for (std::size_t i = 0; i < textNames_.size(); ++i) {
                values_.setText(textNames_[i], fixedString(data + i * kTextSize, kTextSize));
            }
            break;
        }
        case ReqVars: {
            // Ignore messages of a previous definition
            if (m->dwDefineID != varsDefineId_ || m->dwDefineCount != dataNames_.size() ||
                available < dataNames_.size() * sizeof(double)) {
                return;
            }
            for (std::size_t i = 0; i < dataNames_.size(); ++i) {
                values_.set(dataNames_[i], readDouble(data + i * sizeof(double)));
            }
            break;
        }
        case ReqButtonPrimary:
        case ReqButtonSecondary: {
            VariableButton& button = m->dwRequestID == ReqButtonPrimary ? primaryVariable_ : secondaryVariable_;
            if (button.variable.empty() || available < sizeof(double)) {
                return;
            }
            if (readDouble(data) >= 0.5) {
                requests_.push_back(button.request);
                double zero = 0.0;
                succeeded(SimConnect_SetDataOnSimObject(static_cast<HANDLE>(handle_), button.defineId,
                                                        SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                        SIMCONNECT_DATA_SET_FLAG_DEFAULT, 1,
                                                        static_cast<DWORD>(sizeof(zero)), &zero),
                          "reset button variable");
            }
            break;
        }
        default:
            if (m->dwRequestID >= ProbeFirst) {
                onProbeData(raw);
            }
            break;
    }
}

void SimConnectSimulator::onEnumerateInputEvents(const void* raw) {
    const auto* m = static_cast<const SIMCONNECT_RECV_ENUMERATE_INPUT_EVENTS*>(raw);
    if (m->dwRequestID != ReqEnumerateInputs) {
        return;
    }
    const auto* first = reinterpret_cast<const char*>(&m->rgData[0]);
    const std::size_t headerSize = static_cast<std::size_t>(first - static_cast<const char*>(raw));
    const std::size_t count = m->dwArraySize;
    if (headerSize > m->dwSize || count * sizeof(SIMCONNECT_INPUT_EVENT_DESCRIPTOR) > m->dwSize - headerSize) {
        qWarning("SimConnect: malformed input event list");
        return;
    }
    for (std::size_t i = 0; i < count; ++i) {
        SIMCONNECT_INPUT_EVENT_DESCRIPTOR descriptor;
        std::memcpy(&descriptor, first + i * sizeof(descriptor), sizeof(descriptor));
        inputEvents_.add(fixedString(descriptor.Name, sizeof(descriptor.Name)), descriptor.Hash,
                         descriptor.eType == SIMCONNECT_INPUT_EVENT_TYPE_DOUBLE);
    }
    if (m->dwEntryNumber + 1 >= m->dwOutOf) {  // last packet of the list
        inputEventsComplete_ = true;
    }
    applyInputEventSubscriptions();
}

std::optional<std::vector<std::string>> SimConnectSimulator::missingInputEvents(
    const std::vector<std::string>& names) const {
    if (!inputEventsComplete_ || inputEvents_.empty()) {
        return std::nullopt;
    }
    std::vector<std::string> missing;
    for (const auto& name : names) {
        const std::string bare = hasPrefix(name, "B:") ? name.substr(2) : name;
        const auto* entry = inputEvents_.findByName(bare);
        if (entry == nullptr && std::find(missing.begin(), missing.end(), bare) == missing.end()) {
            missing.push_back(bare);
        }
    }
    return missing;
}

void SimConnectSimulator::warnMissingInputEvent(const std::string& name) {
    if (!inputEventsComplete_) {
        qWarning("SimConnect: unknown input event \"%s\"", name.c_str());
        return;
    }
    if (warnedMissing_.insert(name).second) {
        qWarning("SimConnect: the aircraft has no input event \"%s\" (ignored)", name.c_str());
    }
}

void SimConnectSimulator::onInputEventValue(std::uint64_t hash, std::uint32_t type, const void* value,
                                            ReadSource source) {
    if (type != SIMCONNECT_INPUT_EVENT_TYPE_DOUBLE) {
        return;
    }
    const double number = readDouble(value);
    if (source != ReadSource::Immediate && refreshDifferences_ < kMaxLoggedDifferences) {
        // A delayed or periodic read found a value the subscription did not report
        if (const auto* known = inputEvents_.findByHash(hash); known != nullptr && !std::isnan(known->value) &&
                                                               known->value != number) {
            ++refreshDifferences_;
            qInfo("SimConnect: input event \"%s\" was stale in the cache (%g, now %g, %s) [%u/%u]",
                  known->name.c_str(), known->value, number, source == ReadSource::Delayed ? "read-back" : "periodic",
                  refreshDifferences_, kMaxLoggedDifferences);
        }
    }
    if (!inputEvents_.setValue(hash, number)) {
        return;
    }
    if (const auto* entry = inputEvents_.findByHash(hash)) {
        values_.set("B:" + entry->name, number);
    }
}

// --- State ------------------------------------------------------------------------------------------------------------

void SimConnectSimulator::setInFlight(bool inFlight) {
    if (inFlight_ == inFlight) {
        return;
    }
    inFlight_ = inFlight;
    if (!inFlight) {
        paused_ = false;
    }
}

void SimConnectSimulator::onAircraftLoaded() {
    // The identity and the input events belong to the previous aircraft until new ones arrive
    identity_.reset();
    inputEvents_.clear();
    inputEventsComplete_ = false;
    warnedMissing_.clear();
    subscribedInputs_.clear();
    clearInputEventReads();
    enumerateTimer_.invalidate();
    resetInputEventValues();
}

void SimConnectSimulator::updateIdentity(const app::AircraftIdentity& identity) {
    if (identity_ && *identity_ == identity) {
        return;
    }
    const bool replaced = identity_.has_value();
    identity_ = identity;
    qInfo("SimConnect: aircraft \"%s\" (%s / %s)", identity.title.c_str(), identity.atcModel.c_str(),
          identity.atcType.c_str());
    if (replaced) {
        // Another aircraft without AircraftLoaded: start over with the input events
        inputEvents_.clear();
    inputEventsComplete_ = false;
    warnedMissing_.clear();
        subscribedInputs_.clear();
        clearInputEventReads();
        resetInputEventValues();
    }
    enumerateTimer_.invalidate();  // poll() asks for the input events
}

std::optional<app::AircraftIdentity> SimConnectSimulator::aircraft() const {
    if (handle_ == nullptr || !inFlight_) {
        return std::nullopt;
    }
    return identity_;
}

bool SimConnectSimulator::simulationRunning() const {
    if (handle_ == nullptr || !inFlight_) {
        return false;
    }
    // The time is sent on change only, every frame: still for a while means paused
    constexpr qint64 kStillMs = 1500;
    if (simTimeAdvanced_.isValid()) {
        return simTimeAdvanced_.elapsed() < kStillMs;
    }
    return !paused_;
}

// --- Subscriptions ----------------------------------------------------------------------------------------------------

void SimConnectSimulator::subscribe(const std::vector<app::VariableSpec>& variables) {
    if (variables == specs_) {
        return;
    }
    specs_ = variables;

    // Keep the values of the variables which stay subscribed
    domain::VariableSnapshot kept;
    for (const auto& spec : specs_) {
        if (const double value = values_.read(spec.name); !std::isnan(value)) {
            kept.set(spec.name, value);
        }
    }
    values_ = std::move(kept);

    applyVariableSubscription();
    applyInputEventSubscriptions();
}

void SimConnectSimulator::resetInputEventValues() {
    domain::VariableSnapshot kept;
    for (const auto& [name, value] : values_.values()) {
        if (!hasPrefix(name, "B:")) {
            kept.set(name, value);
        }
    }
    values_ = std::move(kept);
}

void SimConnectSimulator::applyVariableSubscription() {
    inputNames_.clear();
    std::vector<const app::VariableSpec*> dataSpecs;
    std::vector<const app::VariableSpec*> textSpecs;
    for (const auto& spec : specs_) {
        if (isText(spec)) {
            // text variables (registration, names of the payload stations) are one string per variable, once a second
            if (hasPrefix(spec.name, "A:")) {
                textSpecs.push_back(&spec);
            }
        } else if (hasPrefix(spec.name, "B:")) {
            inputNames_.push_back(spec.name.substr(2));
        } else if (hasPrefix(spec.name, "A:") || hasPrefix(spec.name, "E:") ||
                   hasPrefix(spec.name, "L:")) {
            if (std::none_of(dataSpecs.begin(), dataSpecs.end(),
                             [&](const app::VariableSpec* other) { return other->name == spec.name; })) {
                dataSpecs.push_back(&spec);
            }
        }
        // Other prefixes (e.g. "VC:") are computed by the aircraft modules
    }

    if (handle_ == nullptr) {
        dataNames_.clear();
        textNames_.clear();
        return;
    }
    auto* h = static_cast<HANDLE>(handle_);

    SimConnect_RequestDataOnSimObject(h, ReqTexts, DefTexts, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT, SIMCONNECT_PERIOD_NEVER);
    SimConnect_ClearDataDefinition(h, DefTexts);
    textNames_.clear();
    for (const auto* spec : textSpecs) {
        const std::string name = simConnectName(spec->name);
        if (succeeded(SimConnect_AddToDataDefinition(h, DefTexts, name.c_str(), nullptr, SIMCONNECT_DATATYPE_STRING64),
                      spec->name.c_str())) {
            textNames_.push_back(spec->name);
        }
    }
    if (!textNames_.empty()) {
        succeeded(SimConnect_RequestDataOnSimObject(h, ReqTexts, DefTexts, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                    SIMCONNECT_PERIOD_SECOND),
                  "request text variables");
    }

    // Stop the old request, then define the new layout under the other id
    SimConnect_RequestDataOnSimObject(h, ReqVars, varsDefineId_, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                      SIMCONNECT_PERIOD_NEVER);
    SimConnect_ClearDataDefinition(h, varsDefineId_);
    varsDefineId_ = varsDefineId_ == DefVarsA ? DefVarsB : DefVarsA;
    SimConnect_ClearDataDefinition(h, varsDefineId_);
    dataNames_.clear();

    for (const auto* spec : dataSpecs) {
        const std::string name = simConnectName(spec->name);
        const std::string unit = unitOrNumber(spec->unit);
        if (succeeded(SimConnect_AddToDataDefinition(h, varsDefineId_, name.c_str(), unit.c_str(),
                                                     SIMCONNECT_DATATYPE_FLOAT64),
                      spec->name.c_str())) {
            dataNames_.push_back(spec->name);
        }
    }
    if (!dataNames_.empty()) {
        succeeded(SimConnect_RequestDataOnSimObject(h, ReqVars, varsDefineId_, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                    SIMCONNECT_PERIOD_VISUAL_FRAME,
                                                    SIMCONNECT_DATA_REQUEST_FLAG_CHANGED),
                  "request variables");
    }
}

// --- Probe (diagnostic) -----------------------------------------------------------------------------------------------

namespace {
// The L: variables of the probe share a definition in groups of this size
constexpr std::size_t kProbeChunk = 40;
}  // namespace

void SimConnectSimulator::probeSubscribe(const std::vector<app::VariableSpec>& variables) {
    if (variables == probeSpecs_) {
        return;
    }
    probeSpecs_ = variables;
    if (probeSpecs_.empty()) {
        probeValues_ = domain::VariableSnapshot();
        probeProblems_.clear();
    }
    applyProbe();
}

std::vector<std::string> SimConnectSimulator::takeProbeProblems() {
    return std::exchange(probeProblems_, {});
}

void SimConnectSimulator::clearProbe() {
    if (handle_ != nullptr) {
        auto* h = static_cast<HANDLE>(handle_);
        for (const auto& chunk : probeChunks_) {
            SimConnect_RequestDataOnSimObject(h, chunk.id, chunk.id, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                              SIMCONNECT_PERIOD_NEVER);
            SimConnect_ClearDataDefinition(h, chunk.id);
        }
    }
    probeChunks_.clear();
}

void SimConnectSimulator::applyProbe() {
    clearProbe();
    if (handle_ == nullptr || probeSpecs_.empty()) {
        return;
    }
    auto* h = static_cast<HANDLE>(handle_);

    const auto lastSendId = [h] {
        DWORD id = 0;
        SimConnect_GetLastSentPacketID(h, &id);
        return static_cast<unsigned long>(id);
    };
    // One definition per chunk; its id is also the request id. Ids are never reused, so a late message of an old
    // layout is recognised (unknown id) and dropped. Chunks are addressed by index: the vector grows.
    const auto newChunk = [&]() {
        ProbeChunk chunk;
        chunk.id = nextProbeId_++;
        probeChunks_.push_back(std::move(chunk));
        return probeChunks_.size() - 1;
    };
    const auto addVariable = [&](std::size_t index, const app::VariableSpec& spec) {
        ProbeChunk& chunk = probeChunks_[index];
        const std::string name = simConnectName(spec.name);
        const std::string unit = unitOrNumber(spec.unit);
        if (SUCCEEDED(SimConnect_AddToDataDefinition(h, chunk.id, name.c_str(), unit.c_str(),
                                                     SIMCONNECT_DATATYPE_FLOAT64))) {
            chunk.names.push_back(spec.name);
            chunk.sendIds.push_back(lastSendId());
        } else {
            probeProblems_.push_back("cannot define " + spec.name);
        }
    };
    const auto request = [&](std::size_t index) {
        ProbeChunk& chunk = probeChunks_[index];
        if (chunk.names.empty()) {
            return;
        }
        if (SUCCEEDED(SimConnect_RequestDataOnSimObject(h, chunk.id, chunk.id, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                        SIMCONNECT_PERIOD_VISUAL_FRAME,
                                                        SIMCONNECT_DATA_REQUEST_FLAG_CHANGED))) {
            chunk.sendIds.push_back(lastSendId());
        }
    };

    std::optional<std::size_t> locals;  // the chunk of L: variables being filled
    for (const auto& spec : probeSpecs_) {
        if (hasPrefix(spec.name, "L:")) {
            if (!locals || probeChunks_[*locals].names.size() >= kProbeChunk) {
                if (locals) {
                    request(*locals);
                }
                locals = newChunk();
            }
            addVariable(*locals, spec);
        } else if (hasPrefix(spec.name, "A:")) {
            // On its own: the simulator rejects a whole definition for one unknown variable
            const std::size_t index = newChunk();
            addVariable(index, spec);
            request(index);
        } else {
            probeProblems_.push_back("unsupported variable (needs an L: or A: prefix): " + spec.name);
        }
    }
    if (locals) {
        request(*locals);
    }
}

void SimConnectSimulator::onProbeData(const void* raw) {
    const auto* m = static_cast<const SIMCONNECT_RECV_SIMOBJECT_DATA*>(raw);
    const auto* data = reinterpret_cast<const char*>(&m->dwData);
    const std::size_t headerSize = static_cast<std::size_t>(data - static_cast<const char*>(raw));
    const std::size_t available = m->dwSize > headerSize ? m->dwSize - headerSize : 0;
    const auto it = std::find_if(probeChunks_.begin(), probeChunks_.end(),
                                 [&](const ProbeChunk& chunk) { return chunk.id == m->dwRequestID; });
    if (it == probeChunks_.end() || m->dwDefineCount != it->names.size() || available < it->names.size() * sizeof(double)) {
        return;
    }
    for (std::size_t i = 0; i < it->names.size(); ++i) {
        probeValues_.set(it->names[i], readDouble(data + i * sizeof(double)));
    }
}

void SimConnectSimulator::onProbeException(unsigned long sendId, unsigned long exception) {
    for (const auto& chunk : probeChunks_) {
        if (std::find(chunk.sendIds.begin(), chunk.sendIds.end(), sendId) == chunk.sendIds.end()) {
            continue;
        }
        std::string names;
        for (std::size_t i = 0; i < chunk.names.size() && i < 3; ++i) {
            names += (i == 0 ? "" : ", ") + chunk.names[i];
        }
        if (chunk.names.size() > 3) {
            names += ", ...";
        }
        probeProblems_.push_back("the simulator rejected " + names + " (SimConnect exception " +
                                 std::to_string(exception) + ")");
        return;
    }
}

void SimConnectSimulator::enumerateInputEvents() {
    enumerateTimer_.start();
    if (handle_ != nullptr) {
        succeeded(SimConnect_EnumerateInputEvents(static_cast<HANDLE>(handle_), ReqEnumerateInputs),
                  "enumerate input events");
    }
}

void SimConnectSimulator::applyInputEventSubscriptions() {
    if (handle_ == nullptr) {
        return;
    }
    auto* h = static_cast<HANDLE>(handle_);

    std::set<std::uint64_t> wanted;
    for (const auto& name : inputNames_) {
        if (const auto* entry = inputEvents_.findByName(name); entry != nullptr && entry->isNumber) {
            wanted.insert(entry->hash);
        } else if (entry == nullptr && inputEventsComplete_) {
            warnMissingInputEvent(name);
        }
    }
    for (auto it = subscribedInputs_.begin(); it != subscribedInputs_.end();) {
        if (wanted.contains(*it)) {
            ++it;
        } else {
            SimConnect_UnsubscribeInputEvent(h, *it);
            it = subscribedInputs_.erase(it);
        }
    }
    for (const std::uint64_t hash : wanted) {
        if (subscribedInputs_.contains(hash)) {
            continue;
        }
        subscribedInputs_.insert(hash);
        succeeded(SimConnect_SubscribeInputEvent(h, hash), "subscribe input event");
        // Subscribing only reports changes: read the current value too
        requestInputEvent(hash, ReadSource::Immediate);
    }
}

void SimConnectSimulator::requestInputEvent(std::uint64_t hash, ReadSource source) {
    if (handle_ == nullptr) {
        return;
    }
    const unsigned requestId = ReqGetInputFirst + (nextGetRequest_++ % 100000);
    if (SUCCEEDED(SimConnect_GetInputEvent(static_cast<HANDLE>(handle_), requestId, hash))) {
        pendingGets_[requestId] = PendingGet{hash, source};
        if (source == ReadSource::Periodic) {
            ++refreshOutstanding_;
        }
    }
}

void SimConnectSimulator::scheduleReadBack(std::uint64_t hash) {
    // No read right now: it would fix the cache and hide a subscription which does not report our own change
    const auto due = std::chrono::steady_clock::now() + kReadBackDelay;
    for (auto& read : delayedReads_) {
        if (read.hash == hash) {  // one pending delayed read per input event
            read.due = due;
            return;
        }
    }
    delayedReads_.push_back(DelayedRead{hash, due});
}

void SimConnectSimulator::serviceInputEventReads() {
    if (handle_ == nullptr || !inFlight_) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    for (auto it = delayedReads_.begin(); it != delayedReads_.end();) {
        if (it->due <= now) {
            const std::uint64_t hash = it->hash;
            it = delayedReads_.erase(it);
            if (subscribedInputs_.contains(hash)) {
                requestInputEvent(hash, ReadSource::Delayed);
            }
        } else {
            ++it;
        }
    }

    if (subscribedInputs_.empty() || (refreshTimer_.isValid() && refreshTimer_.elapsed() < kRefreshIntervalMs)) {
        return;
    }
    if (refreshOutstanding_ > 0) {
        if (refreshTimer_.elapsed() < kRefreshTimeoutMs) {
            return;  // the previous refresh is still pending
        }
        // Its answers are lost: forget them and start again
        for (auto it = pendingGets_.begin(); it != pendingGets_.end();) {
            it = it->second.source == ReadSource::Periodic ? pendingGets_.erase(it) : std::next(it);
        }
        refreshOutstanding_ = 0;
    }
    refreshTimer_.start();
    for (const std::uint64_t hash : subscribedInputs_) {
        requestInputEvent(hash, ReadSource::Periodic);
    }
}

void SimConnectSimulator::clearInputEventReads() {
    pendingGets_.clear();
    delayedReads_.clear();
    refreshOutstanding_ = 0;
    refreshTimer_.invalidate();
}

// --- Actions ----------------------------------------------------------------------------------------------------------

unsigned SimConnectSimulator::clientEventId(const std::string& name) {
    if (const auto it = clientEvents_.find(name); it != clientEvents_.end()) {
        return it->second;
    }
    const unsigned id = nextClientEvent_++;
    if (!succeeded(SimConnect_MapClientEventToSimEvent(static_cast<HANDLE>(handle_), id, name.c_str()),
                   name.c_str())) {
        return SIMCONNECT_UNUSED;
    }
    clientEvents_[name] = id;
    return id;
}

void SimConnectSimulator::execute(const domain::CockpitActions& actions) {
    if (handle_ == nullptr) {
        return;
    }
    for (const auto& action : actions) {
        executeAction(action);
    }
}

void SimConnectSimulator::executeAction(const domain::CockpitAction& action) {
    auto* h = static_cast<HANDLE>(handle_);
    using Kind = domain::CockpitAction::Kind;
    switch (action.kind) {
        case Kind::KeyEvent: {
            const unsigned id = clientEventId(stripPrefix(action.name, "K:"));
            if (id == SIMCONNECT_UNUSED) {
                return;
            }
            succeeded(SimConnect_TransmitClientEvent_EX1(h, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT, id,
                                                         SIMCONNECT_GROUP_PRIORITY_HIGHEST,
                                                         SIMCONNECT_EVENT_FLAG_GROUPID_IS_PRIORITY,
                                                         toDword(action.value), toDword(action.value2)),
                      action.name.c_str());
            break;
        }
        case Kind::InputEvent: {
            const auto* entry = inputEvents_.findByName(stripPrefix(action.name, "B:"));
            if (entry == nullptr || !entry->isNumber) {
                warnMissingInputEvent(stripPrefix(action.name, "B:"));
                return;
            }
            double value = action.value;
            if (succeeded(SimConnect_SetInputEvent(h, entry->hash, static_cast<DWORD>(sizeof(value)), &value),
                      action.name.c_str())) {
                // The subscription may not report our own change: read it back later
                scheduleReadBack(entry->hash);
            }
            break;
        }
        case Kind::StepVariable:
        case Kind::SetVariable: {
            if (!hasPrefix(action.name, "L:") && !hasPrefix(action.name, "A:")) {
                qWarning("SimConnect: cannot set \"%s\" (needs an L: or A: prefix)", action.name.c_str());
                return;
            }
            auto it = setDefines_.find(action.name);
            if (it == setDefines_.end()) {
                const unsigned defineId = nextSetDefine_++;
                if (!succeeded(SimConnect_AddToDataDefinition(h, defineId, simConnectName(action.name).c_str(),
                                                              "number", SIMCONNECT_DATATYPE_FLOAT64),
                               action.name.c_str())) {
                    return;
                }
                it = setDefines_.emplace(action.name, defineId).first;
            }
            double value = action.value;
            if (action.kind == Kind::StepVariable) {
                // a counter: the current value as last read plus the step (an unwritten L-var reads 0)
                const double current = values_.read(action.name);
                if (std::isnan(current) && !hasPrefix(action.name, "L:")) {
                    qWarning("SimConnect: cannot step \"%s\" (not subscribed)", action.name.c_str());
                    return;
                }
                value = (std::isnan(current) ? 0.0 : current) + action.value;
            }
            succeeded(SimConnect_SetDataOnSimObject(h, it->second, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                                    SIMCONNECT_DATA_SET_FLAG_DEFAULT, 1,
                                                    static_cast<DWORD>(sizeof(value)), &value),
                      action.name.c_str());
            break;
        }
    }
}

// --- Buttons ----------------------------------------------------------------------------------------------------------

void SimConnectSimulator::bindButtons(const app::ButtonBinding& primary, const app::ButtonBinding& secondary) {
    primaryBinding_ = primary;
    secondaryBinding_ = secondary;
    applyBindings();
}

void SimConnectSimulator::applyBindings() {
    if (handle_ == nullptr) {
        return;
    }
    auto* h = static_cast<HANDLE>(handle_);

    // Replace the previous bindings
    for (const unsigned id : groupEvents_) {
        SimConnect_RemoveClientEvent(h, kButtonGroup, id);
    }
    groupEvents_.clear();
    eventRequests_.clear();

    const auto bindEvent = [&](const std::string& name, app::SimulatorRequest request) {
        const unsigned id = clientEventId(name);
        if (id == SIMCONNECT_UNUSED || eventRequests_.contains(id)) {
            return;
        }
        if (succeeded(SimConnect_AddClientEventToNotificationGroup(h, kButtonGroup, id, FALSE), name.c_str())) {
            groupEvents_.push_back(id);
            eventRequests_[id] = request;
        }
    };

    bindEvent(kShowEventName, app::SimulatorRequest::ShowWindow);
    if (primaryBinding_.kind == app::ButtonBinding::Kind::SimEvent && !primaryBinding_.value.empty()) {
        bindEvent(primaryBinding_.value, app::SimulatorRequest::PrimaryButton);
    }
    if (secondaryBinding_.kind == app::ButtonBinding::Kind::SimEvent && !secondaryBinding_.value.empty()) {
        bindEvent(secondaryBinding_.value, app::SimulatorRequest::SecondaryButton);
    }
    // The crew buttons must win over the other controls so the user can bind them in the MSFS controls
    succeeded(SimConnect_SetNotificationGroupPriority(h, kButtonGroup, SIMCONNECT_GROUP_PRIORITY_HIGHEST),
              "set button group priority");

    bindVariableButton(primaryVariable_, primaryBinding_);
    bindVariableButton(secondaryVariable_, secondaryBinding_);
}

void SimConnectSimulator::bindVariableButton(VariableButton& button, const app::ButtonBinding& binding) {
    auto* h = static_cast<HANDLE>(handle_);
    if (!button.variable.empty()) {
        SimConnect_RequestDataOnSimObject(h, button.requestId, button.defineId, SIMCONNECT_OBJECT_ID_USER_AIRCRAFT,
                                          SIMCONNECT_PERIOD_NEVER);
        SimConnect_ClearDataDefinition(h, button.defineId);
        button.variable.clear();
    }
    if (binding.kind != app::ButtonBinding::Kind::LocalVariable || binding.value.empty()) {
        return;
    }
    const std::string variable = hasPrefix(binding.value, "L:") ? binding.value : "L:" + binding.value;
    if (!succeeded(SimConnect_AddToDataDefinition(h, button.defineId, variable.c_str(), "number",
                                                  SIMCONNECT_DATATYPE_FLOAT64),
                   variable.c_str())) {
        return;
    }
    button.variable = variable;
    succeeded(SimConnect_RequestDataOnSimObject(h, button.requestId, button.defineId,
                                                SIMCONNECT_OBJECT_ID_USER_AIRCRAFT, SIMCONNECT_PERIOD_SIM_FRAME,
                                                SIMCONNECT_DATA_REQUEST_FLAG_CHANGED),
              "watch button variable");
}

std::vector<app::SimulatorRequest> SimConnectSimulator::takeRequests() {
    return std::exchange(requests_, {});
}

// --- Diagnostics ------------------------------------------------------------------------------------------------------

bool SimConnectSimulator::dumpInputEvents(const QString& filePath, const QStringList& header) const {
    if (inputEvents_.empty()) {
        return false;
    }
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "SimConnect: cannot write" << filePath;
        return false;
    }
    QTextStream out(&file);
    for (const auto& line : header) {
        out << "# " << line << '\n';
    }
    if (identity_) {
        out << "# " << QString::fromStdString(identity_->title) << " (" << QString::fromStdString(identity_->atcModel)
            << ")\n";
    }
    out << "# name\thash\ttype\tvalue\n" << inputEvents_.dump();
    out.flush();
    return file.commit();
}

}  // namespace vc::infra
