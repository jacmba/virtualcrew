#include "CrewSession.h"

#include <algorithm>
#include <cmath>
#include <limits>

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
    bindButtons();
}

void CrewSession::bindButtons() {
    simulator_.bindButtons(settings_.primaryButton, settings_.secondaryButton);
    if (buttons_ != nullptr) {
        buttons_->bind(settings_.primaryButton, settings_.secondaryButton);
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
    checkInputEvents(now);
    handleSimulatorRequests();
    runCommands(now);
    if (inputFocus_ != 0 && now - inputFocusMs_ >= INPUT_FOCUS_TIMEOUT_MS) {
        writeInputFocus(0, now);
    }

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

    speech_.update(now, settings_);
    updateStatus(now);
    notify();
}

void CrewSession::pressPrimary() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        if (crew_) {
            process(crew_->handle(domain::CrewInput::Primary, now, reader_, settings_.virtualSeat()));
        }
    });
}

void CrewSession::pressSecondary() {
    pendingCommands_.emplace_back([this](TimeMs now) {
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
        }
    });
}

void CrewSession::performBriefing(domain::BriefingKind kind, domain::BriefingValues values) {
    pendingCommands_.emplace_back([this, kind, values = std::move(values)](TimeMs now) {
        if (!crew_) {
            return;
        }
        if (auto output = crew_->performBriefing(kind, values, now, reader_, settings_.virtualSeat())) {
            process(std::move(*output));
        } else {
            log(now, LogEntry::Kind::Info, "Start the flight before the briefing");
        }
    });
}

void CrewSession::resetFlight() {
    pendingCommands_.emplace_back([this](TimeMs now) {
        speech_.clear();
        writeInputFocus(0, now);
        if (crew_) {
            crew_->reset(now);
        }
    });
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
        const bool buttonsChanged = settings.primaryButton != settings_.primaryButton ||
                                    settings.secondaryButton != settings_.secondaryButton;
        settings_ = settings;
        settingsRepository_.save(settings_);
        voices_.setVolume(settings_.volume);
        if (buttonsChanged) {
            bindButtons();
        }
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
    return module_ != nullptr ? module_->briefingFields(kind, reader_) : std::vector<BriefingField>{};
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
    inputEventsChecked_ = false;
    module_ = module;
    crew_ = module != nullptr ? std::make_unique<domain::Crew>(module->createSop()) : nullptr;
    simulator_.subscribe(module != nullptr ? module->variables() : std::vector<VariableSpec>{});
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

void CrewSession::process(domain::CrewOutput output) {
    if (!output.actions.empty()) {
        simulator_.execute(output.actions);
    }
    speech_.enqueue(std::move(output.speech));
}

void CrewSession::updateStatus(TimeMs now) {
    status_.connection = simulator_.connectionState();
    status_.aircraftTitle = aircraft_ ? aircraft_->title : "";
    status_.moduleId = module_ != nullptr ? module_->id() : "";
    status_.moduleName = module_ != nullptr ? module_->displayName() : "";

    for (const auto& phrase : speech_.takeStarted()) {
        log(now, LogEntry::Kind::Speech,
            std::string(domain::toString(phrase.seat)) + ": " + voices_.text(phrase.phrase).value_or(phrase.phrase));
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
        return;
    }

    for (const auto& event : crew_->takeEvents()) {
        log(event.time, LogEntry::Kind::Event, describe(event));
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
