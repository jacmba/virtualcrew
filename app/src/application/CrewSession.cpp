#include "CrewSession.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "application/crew/AutoflightReadback.h"
#include "application/crew/FlightPlanCheck.h"
#include "application/crew/LoadSheetBuilder.h"
#include "application/voice/SpeechText.h"
#include "application/voice/SpeechWords.h"
#include "application/voice/SpokenAutoflightOrder.h"
#include "application/voice/SpokenBriefing.h"
#include "domain/SessionVariables.h"

namespace vc::app {

using domain::TimeMs;

namespace {

std::string describe(const domain::CrewEvent& event) {
    using Type = domain::CrewEvent::Type;
    switch (event.type) {
        case Type::FlightStarted: return "Flight started";
        case Type::FlightReset: return "Flight reset";
        case Type::PhaseChanged: return "Phase: " + event.text;
        case Type::PhaseForced: return "Phase forced: " + event.text;
        case Type::ChecklistStarted: return "Checklist started: " + event.text;
        case Type::ChecklistCompleted: return "Checklist completed: " + event.text;
        case Type::ChecklistStopped: return "Checklist stopped: " + event.text;
        case Type::FlowStarted: return "Flow: " + event.text;
        case Type::CheckStarted: return "Check: " + event.text;
        case Type::Order: return "Order: " + event.text;
        case Type::Briefing: return event.text;
        case Type::Note: return event.text;
    }
    return event.text;
}

std::string primaryHint(const domain::Crew& crew) {
    switch (crew.checklistRunner().step()) {
        case domain::ChecklistStep::AwaitingResponse: return "Respond";
        case domain::ChecklistStep::Discrepancy: return "Discrepancy: respond again, or Secondary skips the item";
        case domain::ChecklistStep::None: break;
    }
    return crew.runningCheckId() ? "Secondary ends the check" : "";
}

}  // namespace

double CrewSession::AircraftReader::read(std::string_view name) const {
    if (name == domain::session::CabinCrewEnabled) {
        return session_.settings_.cabinCrew ? 1.0 : 0.0;
    }
    if (name == domain::session::DispatcherEnabled) {
        return session_.settings_.dispatcher ? 1.0 : 0.0;
    }
    if (name == domain::session::CabinBusy) {
        return session_.speech_.cabinBusy(session_.clock_.nowMs()) ? 1.0 : 0.0;
    }
    if (name == SSR_POLICY_VARIABLE) {
        return session_.settings_.ssrPolicy == SsrPolicy::Ivao ? 1.0 : 0.0;
    }
    constexpr std::string_view optionPrefix = "VC:OPTION:";
    if (name.starts_with(optionPrefix) && session_.module_ != nullptr) {
        const std::string key(name.substr(optionPrefix.size()));
        const auto options = session_.module_->options();
        const auto option =
            std::find_if(options.begin(), options.end(), [&key](const AircraftOption& o) { return o.key == key; });
        if (option == options.end()) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        std::string choice = option->defaultChoice;
        if (const auto moduleIt = session_.settings_.aircraftOptions.find(session_.module_->id());
            moduleIt != session_.settings_.aircraftOptions.end()) {
            if (const auto it = moduleIt->second.find(key); it != moduleIt->second.end()) {
                choice = it->second;
            }
        }
        for (std::size_t i = 0; i < option->choices.size(); ++i) {
            if (option->choices[i].key == choice) {
                return static_cast<double>(i);
            }
        }
        return 0.0;
    }
    return session_.simulator_.variables().read(name);
}

std::optional<std::string> CrewSession::AircraftReader::text(std::string_view name) const {
    if (name == SPEECH_LANGUAGE_VARIABLE) {
        return session_.speechLanguage();
    }
    return session_.simulator_.variables().text(name);
}

CrewSession::CrewSession(SimulatorPort& simulator, VoicePort& voices, SettingsRepository& settingsRepository,
                         const Clock& clock, const AircraftRegistry& registry, ButtonInputPort* buttons)
    : simulator_(simulator),
      buttons_(buttons),
      voices_(voices),
      settingsRepository_(settingsRepository),
      clock_(clock),
      registry_(registry),
      settings_(settingsRepository.load()),
      speech_(voices, [this](const domain::CockpitActions& actions) { simulator_.execute(actions); }),
      reader_(*this) {
    voices_.setVolume(settings_.volume);
    voices_.setCabinVolume(settings_.cabinVolume);
    voices_.setLanguage(settings_.voiceLanguage);
    bindButtons();
    voice_.configure(effectiveSettings(settings_, moduleId()));
}

void CrewSession::attachVoiceRecognition(SpeechRecognizerPort* recognizer, HoldObserverPort* softMute,
                                         DiagnosticLog* log) {
    diagnostics_ = log;
    voice_.attach(recognizer, softMute, log);
    voice_.configure(effectiveSettings(settings_, moduleId()));
}

void CrewSession::attachVirtualPurser(VirtualPurserPort* port, std::string moduleId) {
    purserModuleId_ = std::move(moduleId);
    if (port == nullptr) {
        purser_.reset();
        return;
    }
    purser_ = std::make_unique<VirtualPurserControl>(*port, [this](bool warning, const std::string& text) {
        log(clock_.nowMs(), LogEntry::Kind::Info, text);
        if (diagnostics_ != nullptr) {
            warning ? diagnostics_->warning(text) : diagnostics_->info(text);
        }
    });
}

void CrewSession::shutdown() {
    if (purser_ != nullptr) {
        purser_->shutdown();
    }
}

void CrewSession::updateVirtualPurser(TimeMs now) {
    if (purser_ == nullptr) {
        return;
    }
    // the purser of the aircraft stays off only while our cabin crew does the same job for that aircraft
    const bool wanted = lastConnection_ == ConnectionState::Connected && module_ != nullptr &&
                        module_->id() == purserModuleId_ && settings_.cabinCrew;
    purser_->update(wanted, now);
}

void CrewSession::bindButtons() {
    const std::string id = moduleId();
    bound_ = effectiveBindings(settings_, id);
    simulator_.bindButtons(bound_.primary, bound_.secondary);
    if (buttons_ != nullptr) {
        const std::string note = "aircraft override " + id;
        buttons_->bind(bound_.primary, bound_.secondary, bound_.primaryOverridden ? note : std::string_view{},
                       bound_.secondaryOverridden ? note : std::string_view{});
    }
}

void CrewSession::applyAircraftBindings(bool configureVoice) {
    const EffectiveBindings effective = effectiveBindings(settings_, moduleId());
    if (effective == bound_) {
        return;
    }
    const bool buttonsChanged = effective.primary != bound_.primary || effective.secondary != bound_.secondary ||
                                effective.primaryOverridden != bound_.primaryOverridden ||
                                effective.secondaryOverridden != bound_.secondaryOverridden;
    if (buttonsChanged) {
        bindButtons();
    }
    bound_ = effective;
    if (configureVoice) {
        voice_.configure(effectiveSettings(settings_, moduleId()));
    }
}

void CrewSession::tick() {
    const TimeMs now = clock_.nowMs();

    simulator_.poll();
    const auto connection = simulator_.connectionState();
    if (connection != lastConnection_) {
        lastConnection_ = connection;
        log(now, LogEntry::Kind::Info,
            connection == ConnectionState::Connected ? "Connected to the simulator" : "Not connected to the simulator");
        inputFocus_ = 0;
        if (connection == ConnectionState::Connected) {
            writeInputFocus(0, now);
            // a new connection does not know the subscriptions of the previous one
            bindButtons();
            aircraft_.reset();
            activate(nullptr);
        }
    }

    detectAircraft();
    updateVirtualPurser(now);
    checkInputEvents(now);
    handleSimulatorRequests();
    runCommands(now);
    if (inputFocus_ != 0 && now - inputFocusMs_ >= INPUT_FOCUS_TIMEOUT_MS) {
        writeInputFocus(0, now);
    }
    if (loadSheetRequestActive_ && now - loadSheetRequestMs_ >= LOAD_SHEET_REQUEST_TIMEOUT_MS) {
        loadSheetRequestActive_ = false;
        simulator_.execute({domain::CockpitAction::setVariable(LOAD_SHEET_REQUEST_VARIABLE, 0)});
    }
    updateFlightPlan(now);
    updateLoadSheet(now);

    const bool running = simulator_.simulationRunning();
    if (crew_ && running != simulationRunning_) {
        log(now, LogEntry::Kind::Info, running ? "Simulation running" : "Simulation paused");
    }
    simulationRunning_ = running;
    if (crew_ && running) {
        // the crew does not start anything while somebody speaks or is about to
        // busy: speaking, phrases waiting, or the gestures of an order still being performed
        const bool speaking = speech_.speaking(now) || speech_.pending() > 0 || speech_.acting();
        process(crew_->update(now, reader_, settings_.virtualSeat(), speaking));
    }
    updateVoice(now);  // after the crew: what can be said is what the primary button offers now
    checkAutoflight(now);

    speech_.update(now, settings_);
    updateStatus(now);
    notify();
}

void CrewSession::pressPrimary() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        if (voice_.enabled()) {
            // voice recognition: the orders are spoken, the primary button is the hard mute of the microphone
            voice_.toggleHardMute();
            const auto& voice = voice_.status();
            if (!voice.available) {
                log(now, LogEntry::Kind::Info, "Speech recognition not available: " + voice.unavailableReason);
            } else {
                log(now, LogEntry::Kind::Info, voice.hardMuted ? "Microphone muted" : "Listening");
            }
            return;
        }
        if (crew_ && !tooEarlyForChecklist(now)) {
            process(crew_->handle(domain::CrewInput::Primary, now, reader_, settings_.virtualSeat()));
        }
    });
}

bool CrewSession::tooEarlyForChecklist(TimeMs now) {
    if (!crew_->checklistRunner().running() || !(speech_.speaking(now) || speech_.pending() > 0)) {
        return false;
    }
    log(now, LogEntry::Kind::Info, "Primary ignored: the checklist item is still being read");
    return true;
}

void CrewSession::pressPrimaryByVoice() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        if (crew_ && voice_.enabled() && voice_.status().listening() && !tooEarlyForChecklist(now)) {
            process(crew_->handle(domain::CrewInput::Primary, now, reader_, settings_.virtualSeat()), true);
        }
    });
}

void CrewSession::pressSecondary() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        if (spokenBriefing_) {
            cancelSpokenBriefing(now, "secondary button");  // the secondary button gives up the briefing, nothing else
            return;
        }
        if (crew_) {
            process(crew_->handle(domain::CrewInput::Secondary, now, reader_, settings_.virtualSeat()));
        }
    });
}

void CrewSession::startFlight() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        if (!crew_) {
            log(now, LogEntry::Kind::Info, "No supported aircraft");
        } else if (!crew_->startFlight(now)) {
            log(now, LogEntry::Kind::Info, "A flight is already in progress");
        } else {
            briefingDrafts_.clear();  // a new flight: nothing typed or performed before belongs to it
            briefingPerformed_.clear();
        }
    });
}

void CrewSession::performBriefing(domain::BriefingKind kind, domain::BriefingValues values) {
    pendingCommands_.emplace_back([this, kind, values = std::move(values)](TimeMs now) {
        if (!crew_) {
            return;
        }
        if (auto output = crew_->performBriefing(kind, values, now, reader_, settings_.virtualSeat())) {
            briefingDrafts_.erase(kind);
            briefingPerformed_[kind] = values;
            process(std::move(*output));
        } else {
            log(now, LogEntry::Kind::Info, "Start the flight before the briefing");
        }
    });
}

void CrewSession::setBriefingDraft(domain::BriefingKind kind, domain::BriefingValues typed) {
    pendingCommands_.emplace_back([this, kind, typed = std::move(typed)](TimeMs) mutable {
        // a value that is empty is not typed: the field is free for the dictation
        std::erase_if(typed, [](const auto& entry) { return entry.second.empty(); });
        if (typed.empty()) {
            briefingDrafts_.erase(kind);
        } else {
            briefingDrafts_[kind] = std::move(typed);
        }
    });
}

void CrewSession::resetFlight() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        briefingDrafts_.clear();
        briefingPerformed_.clear();
        if (spokenBriefing_) {
            cancelSpokenBriefing(now, "flight reset");
        }
        speech_.clear();
        clearLoadSheet();
        writeInputFocus(0, now);
        if (crew_) {
            crew_->reset(now);
        }
    });
}

void CrewSession::signLoadSheet(std::string captainName) {
    pendingCommands_.emplace_back([this, name = std::move(captainName)](TimeMs now) {
        if (!loadSheet_) {
            log(now, LogEntry::Kind::Info, "There is no load sheet to sign");
            return;
        }
        if (loadSheet_->signedByCaptain) {
            return;
        }
        // printable text only, on one line
        std::string clean;
        for (const char c : name) {
            const auto byte = static_cast<unsigned char>(c);
            clean += byte < 0x20 || byte == 0x7f ? ' ' : c;
        }
        const auto first = clean.find_first_not_of(' ');
        const auto last = clean.find_last_not_of(' ');
        clean = first == std::string::npos ? std::string() : clean.substr(first, last - first + 1);
        if (clean.size() > MAX_CAPTAIN_NAME) {
            clean.resize(MAX_CAPTAIN_NAME);
        }
        if (clean.empty()) {
            return;
        }
        loadSheet_->signedByCaptain = true;
        loadSheet_->captain = clean;
        loadSheet_->signedAtMs = now;
        thanksAt_ = now + domain::LOAD_SHEET_THANKS_DELAY_MS;
        log(now, LogEntry::Kind::Event, "Load sheet signed: " + clean);
    });
}

void CrewSession::openLoadSheet() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        if (loadSheet_) {
            requestLoadSheetWindow(now);
        } else {
            log(now, LogEntry::Kind::Info, "There is no load sheet yet");
        }
    });
}

void CrewSession::requestLoadSheetWindow(TimeMs now) {
    loadSheetRequest_ = loadSheetRequest_ % 1000000 + 1;
    loadSheetRequestMs_ = now;
    loadSheetRequestActive_ = true;
    simulator_.execute({domain::CockpitAction::setVariable(LOAD_SHEET_REQUEST_VARIABLE, loadSheetRequest_)});
}

void CrewSession::clearLoadSheet() {
    sheetWait_.reset();
    incomingLoadSheet_.reset();
    loadSheet_.reset();
    thanksAt_.reset();
    if (loadSheetRequestActive_) {
        loadSheetRequestActive_ = false;
        simulator_.execute({domain::CockpitAction::setVariable(LOAD_SHEET_REQUEST_VARIABLE, 0)});
    }
}

void CrewSession::updateLoadSheet(TimeMs now) {
    if (!thanksAt_ || now < *thanksAt_) {
        return;
    }
    thanksAt_.reset();
    if (settings_.dispatcher) {
        speech_.enqueue({domain::Utterance::dispatcher(std::string(domain::LOAD_SHEET_THANKS_PHRASE)),
                         domain::Utterance::pf(std::string(domain::LOAD_SHEET_REPLY_PHRASE))});
    }
}

void CrewSession::showWindow() {
    if (windowObserver_ != nullptr) {
        windowObserver_->showWindowRequested();
    }
}

void CrewSession::setInputFocus(bool focused, bool numeric) {
    pendingCommands_.emplace_back(
        [this, value = focused ? (numeric ? 2 : 1) : 0](TimeMs now) { writeInputFocus(value, now); });
}

void CrewSession::writeInputFocus(int value, TimeMs now) {
    inputFocus_ = value;
    inputFocusMs_ = now;
    simulator_.execute({domain::CockpitAction::setVariable(INPUT_FOCUS_VARIABLE, value)});
}

void CrewSession::togglePreflightAcceleration() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        if (crew_ && !crew_->togglePreflightAcceleration()) {
            log(now, LogEntry::Kind::Info, "The preflight cannot be accelerated now");
        }
    });
}

void CrewSession::previousPhase() {
    stepPhase(-1);
}

void CrewSession::nextPhase() {
    stepPhase(1);
}

void CrewSession::stepPhase(int direction) {
    pendingCommands_.emplace_back([this, direction](TimeMs now) {
        if (!crew_) {
            return;
        }
        if (auto output = crew_->stepPhase(direction, now, reader_, settings_.virtualSeat())) {
            process(std::move(*output));
        } else {
            log(now, LogEntry::Kind::Info, "Cannot change the phase now");
        }
    });
}

void CrewSession::updateSettings(Settings settings) {
    pendingCommands_.emplace_back([this, settings = std::move(settings)](TimeMs) {
        settings_ = settings;
        settingsRepository_.save(settings_);
        voices_.setVolume(settings_.volume);
        voices_.setCabinVolume(settings_.cabinVolume);
        voices_.setLanguage(settings_.voiceLanguage);
        applyAircraftBindings(false);
        voice_.configure(effectiveSettings(settings_, moduleId()));
    });
}

void CrewSession::runTestAction(const std::string& id) {
    pendingCommands_.emplace_back([this, id](TimeMs now) {
        for (const auto& action : testActions()) {
            if (action.id == id) {
                log(now, LogEntry::Kind::Info, "Test: " + action.label);
                simulator_.execute(action.actions);
                return;
            }
        }
    });
}

std::vector<TestAction> CrewSession::testActions() const {
    return module_ != nullptr ? module_->testActions() : std::vector<TestAction>{};
}

std::vector<BriefingField> CrewSession::briefingFields(domain::BriefingKind kind) const {
    if (module_ == nullptr) {
        return {};
    }
    auto fields = module_->briefingFields(kind, reader_);
    // the form as the captain left it: the defaults of the aircraft, then what the briefing performed contained, then
    // what he said in the briefing being dictated, then what he typed or chose (the draft), which wins over everything
    domain::BriefingValues spoken;
    if (spokenBriefing_ && spokenBriefing_->kind == kind && module_->understandsSpokenBriefing()) {
        spoken = module_->parseSpokenBriefing(kind, spokenBriefing_->transcript, speechLanguage());
    }
    const auto performed = briefingPerformed_.find(kind);
    const auto draft = briefingDrafts_.find(kind);
    for (auto& field : fields) {
        const auto use = [&field](const domain::BriefingValues& values) {
            const auto found = values.find(field.key);
            if (found != values.end()) {
                field.defaultValue = found->second;
                return true;
            }
            return false;
        };
        if (performed != briefingPerformed_.end()) {
            use(performed->second);
        }
        use(spoken);
        if (draft != briefingDrafts_.end() && use(draft->second)) {
            field.typed = true;
        }
    }
    return fields;
}

void CrewSession::addObserver(StatusObserver* observer) {
    if (std::find(observers_.begin(), observers_.end(), observer) == observers_.end()) {
        observers_.push_back(observer);
    }
}

void CrewSession::removeObserver(StatusObserver* observer) {
    observers_.erase(std::remove(observers_.begin(), observers_.end(), observer), observers_.end());
}

void CrewSession::detectAircraft() {
    const auto aircraft = simulator_.aircraft();
    if (aircraft == aircraft_) {
        return;
    }
    aircraft_ = aircraft;
    activate(aircraft ? registry_.find(*aircraft) : nullptr);
    if (aircraft) {
        log(clock_.nowMs(), LogEntry::Kind::Info,
            module_ != nullptr ? "Aircraft: " + module_->displayName()
                               : "Aircraft not supported: " + aircraft->title + " (" + aircraft->atcModel + ")");
    }
}

std::optional<std::vector<std::string>> CrewSession::missingInputEvents() const {
    if (module_ == nullptr) {
        return std::nullopt;
    }
    std::vector<std::string> names;
    for (const auto& spec : module_->variables()) {
        if (spec.name.starts_with("B:")) {
            names.push_back(spec.name);
        }
    }
    return simulator_.missingInputEvents(names);
}

void CrewSession::checkInputEvents(TimeMs now) {
    if (inputEventsChecked_ || module_ == nullptr || !crew_) {
        return;
    }
    const auto missing = missingInputEvents();
    if (!missing) {
        return;  // not enumerated yet
    }
    inputEventsChecked_ = true;
    if (missing->empty()) {
        log(now, LogEntry::Kind::Info, "All the input events of the aircraft were found");
        return;
    }
    std::string text = "Input events not found in the aircraft: ";
    for (std::size_t i = 0; i < missing->size(); ++i) {
        text += (i > 0 ? ", " : "") + (*missing)[i];
    }
    log(now, LogEntry::Kind::Info, text);
}

void CrewSession::activate(const AircraftModule* module) {
    if (module == module_ && (module == nullptr || crew_)) {
        return;
    }
    speech_.clear();
    clearLoadSheet();
    briefingDrafts_.clear();
    briefingPerformed_.clear();
    inputEventsChecked_ = false;
    module_ = module;
    crew_ = module != nullptr ? std::make_unique<domain::Crew>(module->createSop()) : nullptr;
    simulator_.subscribe(module != nullptr ? module->variables() : std::vector<VariableSpec>{});
    applyAircraftBindings();
}

void CrewSession::handleSimulatorRequests() {
    for (const auto request : simulator_.takeRequests()) {
        handleRequest(request);
    }
    if (buttons_ != nullptr) {
        for (const auto request : buttons_->takeRequests()) {
            handleRequest(request);
        }
    }
}

void CrewSession::handleRequest(SimulatorRequest request) {
    switch (request) {
        case SimulatorRequest::PrimaryButton: pressPrimary(); break;
        case SimulatorRequest::SecondaryButton: pressSecondary(); break;
        case SimulatorRequest::ShowWindow:
            if (windowObserver_ != nullptr) {
                windowObserver_->showWindowRequested();
            }
            break;
        case SimulatorRequest::SimulatorQuit:
            if (settings_.closeWithSimulator && windowObserver_ != nullptr) {
                windowObserver_->quitRequested();
            }
            break;
    }
}

void CrewSession::runCommands(TimeMs now) {
    auto commands = std::move(pendingCommands_);
    pendingCommands_.clear();
    for (auto& command : commands) {
        command(now);
    }
}

void CrewSession::process(domain::CrewOutput output, bool spokenByUser) {
    if (!output.actions.empty()) {
        simulator_.execute(output.actions);
    }
    const bool bringsSheet = output.loadSheet.has_value();
    if (bringsSheet) {
        incomingLoadSheet_ = std::move(output.loadSheet);
    }
    if (spokenByUser) {
        // the captain said his part himself: his recorded voice is not played (unless it carries gestures)
        std::erase_if(output.speech, [](const domain::Utterance& utterance) {
            return utterance.speaker == domain::Speaker::Crew && utterance.role == domain::CrewRole::PilotFlying &&
                   utterance.actions.empty();
        });
    }
    if (bringsSheet) {
        const TimeMs now = clock_.nowMs();
        if (!flightPlan_ && !flightPlanFetch_ && !flightPlanRetried_) {
            flightPlanRetried_ = true;
            startFlightPlanFetch(now);  // the first one failed, or the username was set later
        }
        if (flightPlanFetch_) {
            // the dispatcher waits a moment for the plan (the sheet is built without it if it is late)
            sheetWait_ = SheetWait{now + FLIGHT_PLAN_WAIT_MS, std::move(output.speech)};
            return;
        }
        completeIncomingSheet(now);
    }
    speech_.enqueue(std::move(output.speech));
}

void CrewSession::startFlightPlanFetch(TimeMs now) {
    if (flightPlanPort_ == nullptr || settings_.simbriefUsername.empty() || flightPlanFetch_) {
        return;
    }
    auto fetch = std::make_shared<FlightPlanFetch>();
    flightPlanFetch_ = fetch;
    log(now, LogEntry::Kind::Info, "SimBrief: fetching the latest flight plan");
    flightPlanPort_->fetchLatest(settings_.simbriefUsername, [fetch](FlightPlanResult result) {
        fetch->result = std::move(result);
        fetch->done = true;
    });
}

void CrewSession::updateFlightPlan(TimeMs now) {
    if (flightPlanFetch_ && flightPlanFetch_->done) {
        const auto fetch = std::move(flightPlanFetch_);
        flightPlanFetch_.reset();
        if (fetch->result.plan) {
            flightPlan_ = std::move(fetch->result.plan);
            flightPlanReceivedUnix_ = fetch->result.receivedAtUnix;
            log(now, LogEntry::Kind::Info,
                "SimBrief: flight plan received (" + flightPlan_->aircraftIcao + " " + flightPlan_->origin + "-" +
                    flightPlan_->destination + ")");
        } else {
            log(now, LogEntry::Kind::Info, "SimBrief: no flight plan (" + fetch->result.error + ")");
        }
    }
    if (sheetWait_ && (!flightPlanFetch_ || now >= sheetWait_->deadlineMs)) {
        if (flightPlanFetch_) {
            log(now, LogEntry::Kind::Info, "SimBrief: the flight plan is late, the load sheet comes without it");
        }
        auto wait = std::move(*sheetWait_);
        sheetWait_.reset();
        completeIncomingSheet(now);
        speech_.enqueue(std::move(wait.speech));
    }
}

void CrewSession::completeIncomingSheet(TimeMs now) {
    if (!incomingLoadSheet_ || !flightPlan_) {
        return;
    }
    const std::string loaded = aircraft_ ? crew::aircraftIcaoOf(aircraft_->atcModel) : std::string();
    std::string reason;
    if (!crew::flightPlanUsable(*flightPlan_, flightPlanReceivedUnix_, loaded, reason)) {
        log(now, LogEntry::Kind::Info, "SimBrief: flight plan not used, " + reason);
        return;
    }
    crew::applyFlightPlan(*incomingLoadSheet_, *flightPlan_);
    std::string used;
    for (const auto& label : incomingLoadSheet_->fromPlan) {
        used += (used.empty() ? "" : ", ") + label;
    }
    log(now, LogEntry::Kind::Info,
        "SimBrief: load sheet completed with the flight plan (" + (used.empty() ? std::string("nothing") : used) +
            "; the aircraft gives the rest, the CG and the trim)");
}

std::string CrewSession::speechLanguage() const {
    return hasSpeechWords(settings_.voiceLanguage) ? settings_.voiceLanguage : std::string(DEFAULT_VOICE_LANGUAGE);
}

CrewSession::VoicePhrases CrewSession::voicePrimaryPhrases(TimeMs now) const {
    VoicePhrases phrases;
    if (!crew_) {
        return phrases;
    }
    const std::string language = speechLanguage();
    if (spokenBriefing_) {
        // the captain is briefing: nothing else can be said, except to close it once the crew has answered
        if (spokenBriefing_->stage == VoiceStatus::BriefingStage::AwaitingCompletion) {
            const auto completion =
                briefingCompletion(language, spokenBriefing_->kind == domain::BriefingKind::Takeoff);
            phrases.say.emplace_back(completion.say, language);
            for (const auto& form : completion.alsoAccepted) {
                phrases.alsoAccepted.emplace_back(form, language);
            }
        }
        return phrases;
    }
    std::string text;
    // the language of the model that listens for each word: the checklists of the Spanish voice are English
    WordLanguages known;
    for (const auto& phrase : crew_->primarySpeech(now, reader_, settings_.virtualSeat())) {
        const auto written = voices_.text(phrase).value_or(phrase);
        text += (text.empty() ? "" : " ") + written;
        for (auto& form : orderPhraseVariants(phrase, language)) {
            phrases.alsoAccepted.push_back(std::move(form));
        }
        auto tag = voices_.recognitionLanguage(phrase);
        for (const auto& word : wordsOf(normalizeSpeech(written))) {
            known.emplace(word, tag.empty() ? language : tag);
        }
    }
    const auto formOf = [&](const std::string& form) { return recognitionForm(form, known, language); };
    if (!text.empty()) {
        // what the captain really says: "thirty" for "three zero", then the short forms of the item
        // ("down three green" for "Down"), each with its own number forms. The hint shows the main phrase only
        const auto forms = spokenVariants(text, language);
        for (std::size_t i = 1; i < forms.size(); ++i) {
            if (auto form = formOf(forms[i]); form.recognized) {
                phrases.alsoAccepted.push_back(std::move(form));
            }
        }
        if (crew_->checklistRunner().running()) {
            for (const auto& alternative : crew_->primarySpeechAlternatives(reader_)) {
                for (const auto& form : spokenVariants(alternative, language)) {
                    if (auto tagged = formOf(form); tagged.recognized) {
                        phrases.alsoAccepted.push_back(std::move(tagged));
                    }
                }
            }
        }
        const auto main = normalizeSpeech(text);
        phrases.say.push_back(formOf(main));
        if (crew_->checklistRunner().running() && main != "checked") {
            // a checklist response can always be given as "checked": the long ones with values ("twelve thousand
            // four hundred kilograms, pumps on", "heading two seven zero, altimeter ...") are hard to say exactly
            auto checkedLanguage = voices_.recognitionLanguage("respChecked");
            phrases.say.emplace_back("checked", checkedLanguage.empty() ? std::string("en") : checkedLanguage);
        }
    } else if (const auto action = crew_->nextPrimaryAction(now, reader_, settings_.virtualSeat());
               !action.label.empty()) {
        // an action without phrase of its own: "Line-up", "Flight control check" (labels of the interface, English)
        phrases.say.emplace_back(action.label, "en");
        // the other ways to say it ("flight controls check", "control check", "prueba de mandos")
        for (auto& form : actionLabelVariants(normalizeSpeech(action.label), language)) {
            phrases.alsoAccepted.push_back(std::move(form));
        }
    }
    return phrases;
}

bool CrewSession::spokenBriefingPossible() const {
    // not while a checklist is being read: the challenges and responses are the conversation of the moment
    return crew_ && module_ != nullptr && module_->understandsSpokenBriefing() && !spokenBriefing_ &&
           !crew_->checklistRunner().running();
}

std::vector<RecognizedPhrase> CrewSession::briefingStartPhrases() {
    std::vector<RecognizedPhrase> phrases;
    briefingStartKinds_.clear();
    if (!spokenBriefingPossible()) {
        return phrases;
    }
    const std::string language = speechLanguage();
    for (const auto kind : {domain::BriefingKind::Takeoff, domain::BriefingKind::Approach}) {
        if (!crew_->briefingAvailable(kind)) {
            continue;
        }
        for (auto& phrase : app::briefingStartPhrases(language, kind == domain::BriefingKind::Takeoff)) {
            briefingStartKinds_.emplace_back(normalizeSpeech(phrase), kind);
            phrases.emplace_back(std::move(phrase), language);
        }
    }
    return phrases;
}

std::vector<RecognizedPhrase> CrewSession::commandPhrases(TimeMs now) {
    std::vector<RecognizedPhrase> phrases;
    voiceCommands_.clear();
    if (!crew_ || spokenBriefing_) {
        return phrases;
    }
    const std::string language = speechLanguage();
    const auto seat = settings_.virtualSeat();
    // every form of a phrase of the catalogue (its number forms, the other ways to say it) is one command
    const auto add = [&](const domain::PhraseId& phrase, const VoiceCommand& command) {
        const auto written = voices_.text(phrase).value_or(phrase);
        const auto tag = voices_.recognitionLanguage(phrase);
        WordLanguages known;
        for (const auto& word : wordsOf(normalizeSpeech(written))) {
            known.emplace(word, tag.empty() ? language : tag);
        }
        std::vector<RecognizedPhrase> forms;
        for (const auto& form : spokenVariants(written, language)) {
            forms.push_back(recognitionForm(form, known, language));
        }
        for (auto& form : orderPhraseVariants(phrase, language)) {
            forms.push_back(std::move(form));
        }
        for (auto& form : forms) {
            if (form.recognized) {
                voiceCommands_.emplace_back(normalizeSpeech(form.text), command);
                phrases.push_back(std::move(form));
            }
        }
    };
    if (crew_->phase() == domain::FlightPhase::Idle) {
        // "let's get started" does what the Start flight button does
        for (const auto& text : startFlightPhrases(language)) {
            WordLanguages known;
            for (const auto& word : wordsOf(normalizeSpeech(text))) {
                known.emplace(word, language);
            }
            auto form = recognitionForm(normalizeSpeech(text), known, language);
            if (form.recognized) {
                voiceCommands_.emplace_back(normalizeSpeech(form.text), VoiceCommand{VoiceCommand::Kind::StartFlight, {}, {}});
                phrases.push_back(std::move(form));
            }
        }
    }
    if (crew_->goAroundAvailable(now, reader_, seat)) {
        for (const auto& phrase : crew_->goAroundPhrases()) {
            add(phrase, VoiceCommand{VoiceCommand::Kind::GoAround, {}, {}});
        }
    }
    if (crew_->minimumsContinueAvailable(now, reader_, seat)) {
        add("minimumsContinue", VoiceCommand{VoiceCommand::Kind::Continue, {}, {}});
    }
    for (const auto& order : crew_->freeOrders(now, reader_, seat)) {
        add(order.phrase, VoiceCommand{VoiceCommand::Kind::Order, order.procedure, order.id});
    }
    return phrases;
}

void CrewSession::hearCommand(const std::string& text, TimeMs now) {
    const auto it = std::find_if(voiceCommands_.begin(), voiceCommands_.end(),
                                 [&text](const auto& entry) { return entry.first == text; });
    if (it == voiceCommands_.end()) {
        return;
    }
    const VoiceCommand command = it->second;
    (void)now;
    pendingCommands_.emplace_back([this, command](TimeMs at) {
        if (!crew_ || !voice_.enabled() || !voice_.status().listening()) {
            return;
        }
        const auto seat = settings_.virtualSeat();
        switch (command.kind) {
            case VoiceCommand::Kind::GoAround: process(crew_->goAround(at, reader_, seat), true); break;
            case VoiceCommand::Kind::Continue: process(crew_->continueAtMinimums(at, reader_, seat), true); break;
            case VoiceCommand::Kind::StartFlight:
                if (crew_->startFlight(at)) {
                    briefingDrafts_.clear();
                    briefingPerformed_.clear();
                    log(at, LogEntry::Kind::Info, "Flight started by voice");
                }
                break;
            case VoiceCommand::Kind::Order:
                process(crew_->giveFreeOrder(command.procedure, command.id, at, reader_, seat), true);
                break;
        }
    });
}

void CrewSession::startSpokenBriefing(domain::BriefingKind kind, TimeMs now) {
    if (!spokenBriefingPossible() || !crew_->briefingAvailable(kind)) {
        return;
    }
    spokenBriefing_ = SpokenBriefing{kind, VoiceStatus::BriefingStage::Dictating, now, {}};
    voice_.setDictation(true);
    speech_.enqueue(crew_->spokenBriefingStart(kind, now, reader_, settings_.virtualSeat()));
    log(now, LogEntry::Kind::Info,
        std::string(kind == domain::BriefingKind::Takeoff ? "Departure" : "Approach") +
            " briefing: listening, say \"" + anyQuestionsPhrase(speechLanguage()) + "\" to finish");
}

void CrewSession::hearBriefing(const std::string& text, TimeMs now) {
    auto& briefing = *spokenBriefing_;
    briefing.lastActivityMs = now;
    if (cancelsBriefingDictation(text, speechLanguage())) {
        cancelSpokenBriefing(now, "cancelled by the captain");
        return;
    }
    briefing.transcript += (briefing.transcript.empty() ? "" : " ") + text;
    if (endsBriefingDictation(text, speechLanguage())) {
        endBriefingDictation(now);
    }
}

void CrewSession::endBriefingDictation(TimeMs now) {
    auto& briefing = *spokenBriefing_;
    voice_.setDictation(false);
    briefing.stage = VoiceStatus::BriefingStage::AwaitingCompletion;
    briefing.lastActivityMs = now;
    speech_.enqueue({domain::Utterance::pm("noQuestions")});

    const auto spoken = module_->parseSpokenBriefing(briefing.kind, briefing.transcript, speechLanguage());
    std::vector<std::string> ignored;
    const auto parsed = spokenWithoutTyped(briefing.kind, spoken, ignored);
    std::string understood;
    for (const auto& [key, value] : parsed) {
        understood += (understood.empty() ? "" : ", ") + key + " " + value;
    }
    std::string ignoredText;
    for (const auto& item : ignored) {
        ignoredText += (ignoredText.empty() ? "" : ", ") + item;
    }
    const auto draft = briefingDrafts_.find(briefing.kind);
    std::string missing;
    for (const auto& field : module_->briefingFields(briefing.kind, reader_)) {
        // the free text items are not expected; the others keep the default of the form when not said
        const bool typed = draft != briefingDrafts_.end() && draft->second.count(field.key) != 0;
        if (field.type != BriefingField::Type::Text && !typed && parsed.find(field.key) == parsed.end()) {
            missing += (missing.empty() ? "" : ", ") + field.key;
        }
    }
    log(now, LogEntry::Kind::Info,
        "Briefing understood: " + (understood.empty() ? std::string("nothing") : understood) +
            (ignoredText.empty() ? "" : " (ignored, typed in the form: " + ignoredText + ")") +
            (missing.empty() ? "" : " (not said, default used: " + missing + ")"));
}

domain::BriefingValues CrewSession::spokenWithoutTyped(domain::BriefingKind kind, domain::BriefingValues spoken,
                                                       std::vector<std::string>& ignored) const {
    const auto draft = briefingDrafts_.find(kind);
    if (draft == briefingDrafts_.end()) {
        return spoken;
    }
    for (auto it = spoken.begin(); it != spoken.end();) {
        if (draft->second.count(it->first) != 0) {
            ignored.push_back(it->first + " " + it->second);
            it = spoken.erase(it);
        } else {
            ++it;
        }
    }
    return spoken;
}

void CrewSession::completeSpokenBriefing(TimeMs now) {
    const auto briefing = *spokenBriefing_;
    spokenBriefing_.reset();
    // the defaults of the form (V-speeds of the FMC ...), then what the captain said
    domain::BriefingValues values;
    for (const auto& field : module_->briefingFields(briefing.kind, reader_)) {
        values[field.key] = field.defaultValue;
    }
    std::vector<std::string> ignored;
    for (auto& [key, value] : spokenWithoutTyped(
             briefing.kind, module_->parseSpokenBriefing(briefing.kind, briefing.transcript, speechLanguage()), ignored)) {
        values[key] = std::move(value);
    }
    // what the captain typed in the form comes first of all: over the defaults and over what he said
    if (const auto draft = briefingDrafts_.find(briefing.kind); draft != briefingDrafts_.end()) {
        for (const auto& [key, value] : draft->second) {
            values[key] = value;
        }
        briefingDrafts_.erase(draft);
    }
    // what the captain said is not read again, and the crew says nothing after "briefing complete"
    if (!crew_->performBriefing(briefing.kind, values, now, reader_, settings_.virtualSeat(), true)) {
        log(now, LogEntry::Kind::Info, "Start the flight before the briefing");
    } else {
        briefingPerformed_[briefing.kind] = values;
    }
}

void CrewSession::cancelSpokenBriefing(TimeMs now, const std::string& reason) {
    if (!spokenBriefing_) {
        return;
    }
    spokenBriefing_.reset();
    voice_.setDictation(false);
    log(now, LogEntry::Kind::Info, "Briefing cancelled (" + reason + "), nothing stored");
}

const std::vector<RecognizedPhrase>& CrewSession::autoflightPhrases() {
    const bool supported = crew_ && module_ != nullptr && module_->understandsAutoflight();
    const std::string language = speechLanguage();
    const std::string key = supported ? module_->id() + ":" + language : std::string();
    if (key == autoflightPhrasesKey_) {
        return autoflightPhrases_;
    }
    autoflightPhrasesKey_ = key;
    autoflightPhrases_.clear();
    if (!supported) {
        return autoflightPhrases_;
    }
    // the values in the language of the voice (and the English forms, said by the Spanish voice too), the modes in English
    for (auto& phrase : autoflightOrderPhrases(language, false)) {
        autoflightPhrases_.emplace_back(std::move(phrase), language);
    }
    if (language != "en") {
        for (auto& phrase : autoflightOrderPhrases("en", true)) {
            autoflightPhrases_.emplace_back(std::move(phrase), "en");
        }
    }
    for (auto& phrase : autoflightModePhrases()) {
        autoflightPhrases_.emplace_back(std::move(phrase), "en");
    }
    return autoflightPhrases_;
}

bool CrewSession::autoflightPhaseAllowed(domain::FlightPhase phase) {
    switch (phase) {
        case domain::FlightPhase::Idle:
        case domain::FlightPhase::Takeoff:   // the roll: the FMA callouts and the rotation
        case domain::FlightPhase::Landing:   // the landing: the flare, the roll out and the callouts
        case domain::FlightPhase::GoAround:  // the crew is busy with the missed approach
            return false;
        default: return true;
    }
}

bool CrewSession::autoflightGearUpWindow() const {
    if (!crew_ || module_ == nullptr) {
        return false;
    }
    const auto phase = crew_->phase();
    return (phase == domain::FlightPhase::Takeoff || phase == domain::FlightPhase::AfterTakeoff) &&
           module_->airborne(reader_) && module_->gearSelectedUp(reader_);
}

bool CrewSession::autoflightOrdersOpen(TimeMs now, bool somethingExpected) {
    std::string why;
    if (!crew_ || module_ == nullptr || !module_->understandsAutoflight()) {
        autoflightIdleSince_.reset();
        autoflightOpen_ = false;
        autoflightState_.clear();
        return false;  // nothing to listen for
    }
    if (spokenBriefing_) {
        why = "a briefing is being said";
    } else if (somethingExpected) {
        why = "the crew expects something from the captain";
    } else {
        if (!autoflightPhaseAllowed(crew_->phase())) {
            why = std::string("phase ") + std::string(domain::toString(crew_->phase()));
        }
        if (why.empty() && crew_->state().busy()) {
            why = "a flow, a check or a checklist is in progress";
        }
    }
    if (!module_->airborne(reader_)) {
        why = "on the ground";  // never on the ground: nothing to set on the panel, and "vertical speed" is not an order
    } else if (!spokenBriefing_ && autoflightGearUpWindow()) {
        why.clear();  // the climb after takeoff, gear up: the captain flies and ATC clears him higher; the orders of the
                      // takeoff flows (flaps, ...) stay in the grammar next to these
        autoflightIdleSince_ = now - AUTOFLIGHT_IDLE_MS;
    }
    if (!why.empty()) {
        autoflightIdleSince_.reset();
    } else if (!autoflightIdleSince_) {
        autoflightIdleSince_ = now;
    }
    autoflightOpen_ = why.empty() && autoflightIdleSince_ && now - *autoflightIdleSince_ >= AUTOFLIGHT_IDLE_MS;
    if (why.empty() && !autoflightOpen_) {
        why = "waiting for the crew to be idle";
    }
    const std::string state = autoflightOpen_ ? "listening" : "not listening (" + why + ")";
    if (state != autoflightState_) {
        autoflightState_ = state;
        if (diagnostics_ != nullptr) {
            diagnostics_->info("Autopilot orders: " + state);
        }
    }
    return autoflightOpen_;
}

void CrewSession::hearAutoflightOrder(const std::string& text, TimeMs now) {
    if (!crew_ || module_ == nullptr || !module_->understandsAutoflight() || spokenBriefing_) {
        return;
    }
    if (!autoflightOpen_) {
        // said just before the moment ended: something else is expected now and the words may belong to it
        log(now, LogEntry::Kind::Info, "Autopilot order ignored, something else is expected now: \"" + text + "\"");
        return;
    }
    const auto parsed = parseSpokenAutoflightOrder(text, speechLanguage());
    if (parsed.result == SpokenAutoflight::Result::NotAnOrder) {
        log(now, LogEntry::Kind::Info, "Autopilot order not understood: \"" + text + "\"");
        return;
    }
    if (parsed.result == SpokenAutoflight::Result::Invalid) {
        log(now, LogEntry::Kind::Info, "Autopilot order not done: " + parsed.reason);
        return;
    }
    const auto what = crew::describeAutoflight(parsed.order);
    auto plan = module_->planAutoflight(parsed.order, reader_);
    if (!plan.accepted) {
        log(now, LogEntry::Kind::Info, "Autopilot order not done (" + what + "): " + plan.reason);
        return;
    }
    log(now, LogEntry::Kind::Event, "Autopilot order: " + what);
    speech_.enqueue(crew::autoflightReadbackSpeech(parsed.order, std::move(plan.gestures)));
    if (parsed.order.kind != domain::AutoflightKind::Mode) {
        autoflightCheck_ = AutoflightCheck{parsed.order, now + AUTOFLIGHT_SETTLE_MS, 0};
    } else {
        autoflightCheck_.reset();
    }
}

void CrewSession::checkAutoflight(TimeMs now) {
    if (!autoflightCheck_) {
        return;
    }
    if (!crew_ || module_ == nullptr) {
        autoflightCheck_.reset();
        return;
    }
    auto& check = *autoflightCheck_;
    if (speech_.speaking(now) || speech_.pending() > 0 || speech_.acting()) {
        check.dueMs = std::max(check.dueMs, now + AUTOFLIGHT_SETTLE_MS);  // after the readback and the knobs
        return;
    }
    if (now < check.dueMs) {
        return;
    }
    const auto what = crew::describeAutoflight(check.order);
    auto plan = module_->planAutoflight(check.order, reader_, true);
    if (plan.accepted && plan.gestures.empty()) {
        log(now, LogEntry::Kind::Info, "Autopilot order checked: the panel shows " + what);
        autoflightCheck_.reset();
        return;
    }
    if (!plan.accepted || check.corrections >= AUTOFLIGHT_MAX_CORRECTIONS) {
        log(now, LogEntry::Kind::Info,
            "Autopilot order: the panel does not show " + what + (plan.accepted ? "" : " (" + plan.reason + ")"));
        autoflightCheck_.reset();
        return;
    }
    ++check.corrections;
    check.dueMs = now + AUTOFLIGHT_SETTLE_MS;
    log(now, LogEntry::Kind::Info, "Autopilot order: the panel does not show " + what + ", correcting");
    speech_.act(plan.gestures, now, what);
}

void CrewSession::updateVoice(TimeMs now) {
    if (!voice_.enabled() || !crew_) {
        spokenBriefing_.reset();  // the mode was switched off or the aircraft changed
        voice_.setDictation(false);
        autoflightCheck_.reset();
        autoflightIdleSince_.reset();
        autoflightOpen_ = false;
        autoflightState_.clear();
        if (!voice_.enabled()) {
            return;
        }
    }
    if (spokenBriefing_ && now - spokenBriefing_->lastActivityMs >= BRIEFING_TIMEOUT_MS) {
        cancelSpokenBriefing(now, "timeout");
    }
    const auto briefingPhrases = briefingStartPhrases();
    voice_.setBriefingPhrases(briefingPhrases);
    const auto phrases = voicePrimaryPhrases(now);
    voice_.setPrimaryPhrases(phrases.say, phrases.alsoAccepted);
    voice_.setCommandPhrases(commandPhrases(now));
    // the orders of the panel only when nothing else is expected: otherwise their words are not in the grammar
    // (the start of a briefing is the captain's own initiative, with words of its own: it does not close them)
    if (autoflightOrdersOpen(now, !phrases.say.empty())) {
        voice_.setOrderPhrases(autoflightPhrases(), autoflightPhrasesKey_);
    } else {
        voice_.setOrderPhrases({}, "closed");
    }
    // deaf while somebody in the cockpit speaks (and a moment after, for the echo of the room): the crew must not hear
    // itself, and what the captain says over a challenge is not a response to it. The cabin PA is not for the pilots:
    // the captain can speak over it
    if (speech_.speaking(now) || speech_.pending() > 0) {
        lastAudibleMs_ = now;
    }
    voice_.setCrewSpeaking(lastAudibleMs_ && now - *lastAudibleMs_ < ECHO_TAIL_MS);
    for (const auto& heard : voice_.poll()) {
        log(now, LogEntry::Kind::Info, "Heard: " + heard.describe());
        if (heard.outcome == VoiceHeard::Outcome::Primary) {
            if (spokenBriefing_) {
                completeSpokenBriefing(now);  // the only primary phrase while briefing is "briefing complete"
            } else {
                pressPrimaryByVoice();
            }
        } else if (heard.outcome == VoiceHeard::Outcome::BriefingStart) {
            for (const auto& [text, kind] : briefingStartKinds_) {
                if (text == heard.text) {
                    startSpokenBriefing(kind, now);
                    break;
                }
            }
        } else if (heard.outcome == VoiceHeard::Outcome::Command) {
            hearCommand(heard.text, now);
        } else if (heard.outcome == VoiceHeard::Outcome::Order) {
            hearAutoflightOrder(heard.text, now);
        } else if (heard.outcome == VoiceHeard::Outcome::Dictation && spokenBriefing_ &&
                   spokenBriefing_->stage == VoiceStatus::BriefingStage::Dictating) {
            hearBriefing(heard.text, now);
        }
    }
}

void CrewSession::updateStatus(TimeMs now) {
    status_.voice = voice_.status();
    if (spokenBriefing_) {
        status_.voice.briefingStage = spokenBriefing_->stage;
        status_.voice.briefingName = spokenBriefing_->kind == domain::BriefingKind::Takeoff ? "departure" : "approach";
    }
    status_.connection = simulator_.connectionState();
    status_.aircraftTitle = aircraft_ ? aircraft_->title : "";
    status_.moduleId = module_ != nullptr ? module_->id() : "";
    status_.moduleName = module_ != nullptr ? module_->displayName() : "";

    for (const auto& phrase : speech_.takeStarted()) {
        if (phrase.speaker == domain::Speaker::Dispatcher && phrase.phrase == domain::LOAD_SHEET_PHRASE &&
            incomingLoadSheet_) {
            // the dispatcher hands over the sheet: the window opens in the simulator
            loadSheet_ = LoadSheetRecord{std::move(*incomingLoadSheet_), false, {}, 0};
            incomingLoadSheet_.reset();
            log(now, LogEntry::Kind::Event, "Load sheet delivered");
            requestLoadSheetWindow(now);
        }
        if (phrase.speaker == domain::Speaker::Dispatcher) {
            log(now, LogEntry::Kind::Speech, "DI: " + voices_.text(phrase.phrase).value_or(phrase.phrase));
        } else if (phrase.speaker == domain::Speaker::Effect) {
            log(now, LogEntry::Kind::Speech, "FX: [" + phrase.phrase + "]");
        } else if (phrase.speaker == domain::Speaker::Attendant) {
            // cabin crew: FA on the interphone, PA on the cabin loudspeakers
            log(now, LogEntry::Kind::Speech,
                std::string(phrase.tag()) + ": " + voices_.text(phrase.phrase).value_or(phrase.phrase));
        } else {
            log(now, LogEntry::Kind::Speech,
                std::string(domain::toString(phrase.seat)) + ": " + voices_.text(phrase.phrase).value_or(phrase.phrase));
        }
    }

    if (!crew_) {
        status_.phase = domain::FlightPhase::Idle;
        status_.nextAction.clear();
        status_.primaryHint.clear();
        status_.checklistName.clear();
        status_.checklistItem.clear();
        status_.checklistStep = domain::ChecklistStep::None;
        status_.doneChecklists.clear();
        status_.flowName.clear();
        status_.flowItem.clear();
        status_.runningCheck.clear();
        status_.preflightRemainingS = 0;
        status_.preflightDurationS = 0;
        status_.preflightAccelerated = false;
        status_.takeoffBriefingDone = false;
        status_.approachBriefingDone = false;
        status_.takeoffBriefingAvailable = false;
        status_.approachBriefingAvailable = false;
        status_.loadSheetAvailable = false;
        status_.loadSheetSigned = false;
        return;
    }

    for (const auto& event : crew_->takeEvents()) {
        if (event.type == domain::CrewEvent::Type::FlightStarted || event.type == domain::CrewEvent::Type::FlightReset) {
            clearLoadSheet();  // a new flight, a new load sheet
            flightPlan_.reset();
            flightPlanFetch_.reset();
            flightPlanRetried_ = false;
            startFlightPlanFetch(now);
        }
        log(event.time, LogEntry::Kind::Event, describe(event));
        if (event.type == domain::CrewEvent::Type::Note && diagnostics_ != nullptr) {
            diagnostics_->info(event.text);
        }
    }

    const auto& runner = crew_->checklistRunner();
    status_.phase = crew_->phase();
    status_.nextAction = crew_->nextPrimaryAction(now, reader_, settings_.virtualSeat()).label;
    status_.primaryHint = primaryHint(*crew_);
    status_.checklistName = runner.currentChecklistName().value_or("");
    status_.checklistItem = runner.currentItemName().value_or("");
    status_.checklistStep = runner.step();
    status_.doneChecklists.assign(crew_->doneChecklists().begin(), crew_->doneChecklists().end());
    status_.flowName = crew_->flowRunner().currentFlowName().value_or("");
    status_.flowItem = crew_->flowRunner().currentItem().value_or("");
    // rounded up: the countdown shows 0 only when over
    status_.preflightRemainingS = static_cast<int>((crew_->preflightRemainingMs() + 999) / 1000);
    status_.preflightDurationS = static_cast<int>(crew_->preflightDurationMs() / 1000);
    status_.preflightAccelerated = crew_->preflightAccelerated();
    status_.runningCheck = crew_->runningCheckId().value_or("");
    status_.takeoffBriefingDone = crew_->briefingDone(domain::BriefingKind::Takeoff);
    status_.approachBriefingDone = crew_->briefingDone(domain::BriefingKind::Approach);
    status_.takeoffBriefingAvailable = crew_->briefingAvailable(domain::BriefingKind::Takeoff);
    status_.approachBriefingAvailable = crew_->briefingAvailable(domain::BriefingKind::Approach);
    status_.loadSheetAvailable = loadSheet_.has_value();
    status_.loadSheetSigned = loadSheet_ && loadSheet_->signedByCaptain;
}

void CrewSession::log(TimeMs now, LogEntry::Kind kind, std::string text) {
    status_.log.push_back(LogEntry{now, kind, std::move(text)});
    while (status_.log.size() > MAX_LOG_ENTRIES) {
        status_.log.pop_front();
    }
}

void CrewSession::notify() {
    for (auto* observer : observers_) {
        observer->statusChanged(status_);
    }
}

}  // namespace vc::app
