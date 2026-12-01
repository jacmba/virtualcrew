#include "Crew.h"

#include <algorithm>

namespace vc::domain {

namespace {

/** Guard against a SOP whose phase transitions loop */
constexpr int MAX_PHASE_CHANGES_PER_UPDATE = 8;

}  // namespace

Crew::Crew(std::unique_ptr<Sop> sop) : sop_(std::move(sop)) {
    for (auto& procedure : sop_->procedures()) {
        procedures_.emplace_back(std::move(procedure));
    }
    flows_ = sop_->flows();
    checklists_ = sop_->checklists();
    checks_ = sop_->createChecks();
    monitors_ = sop_->createMonitors();
    resetFlight();
}

CrewOutput Crew::update(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) {
    CrewOutput output;
    const auto ctx = context(now, aircraft, virtualSeat);

    // the procedures make their callouts in the phases they belong to
    for (auto& runner : procedures_) {
        if (sop_->isProcedureActive(runner.id(), ctx)) {
            output.append(runner.update(aircraft));
        }
    }

    for (int i = 0; i < MAX_PHASE_CHANGES_PER_UPDATE; ++i) {
        const auto next = sop_->nextPhase(ctx);
        if (!next || *next == phase_) {
            break;
        }
        enterPhase(*next, ctx, output);
    }

    if (phase_ != FlightPhase::Idle) {
        for (const auto& definition : flows_) {
            if (definition.trigger && !startedFlows_.contains(definition.flow.id) && definition.trigger(ctx)) {
                startFlow(definition.flow.id, now);
            }
        }
    }
    output.append(flowRunner_.update(now, aircraft));
    trackFlows();

    for (auto& check : checks_) {
        if (check->running()) {
            output.append(check->update(ctx));
        }
    }

    output.append(checklistRunner_.update(aircraft));
    if (const auto completed = checklistRunner_.takeCompleted()) {
        doneChecklists_.insert(*completed);
        log(now, CrewEvent::Type::ChecklistCompleted, *completed);
    }

    for (auto& monitor : monitors_) {
        output.append(monitor->update(ctx));
    }
    return output;
}

CrewOutput Crew::handle(CrewInput input, TimeMs now, const VariableReader& aircraft, Seat virtualSeat) {
    CrewOutput output;
    const auto ctx = context(now, aircraft, virtualSeat);

    if (checklistRunner_.running()) {
        if (input == CrewInput::Secondary) {
            log(now, CrewEvent::Type::ChecklistStopped, checklistRunner_.currentChecklistId().value_or(""));
        }
        output.append(checklistRunner_.input(input, aircraft));
        if (const auto completed = checklistRunner_.takeCompleted()) {
            doneChecklists_.insert(*completed);
            log(now, CrewEvent::Type::ChecklistCompleted, *completed);
        }
        return output;
    }

    for (auto& check : checks_) {
        if (check->running()) {
            // the pilot monitoring watches the check, the secondary button ends it
            if (input == CrewInput::Secondary) {
                check->skip();
            }
            return output;
        }
    }

    if (input == CrewInput::Secondary) {
        if (const auto id = sop_->activeOrderProcedure(ctx)) {
            if (auto* runner = findProcedure(*id)) {
                output.append(runner->input(CrewInput::Secondary, aircraft));
            }
        }
        return output;
    }

    executePrimary(sop_->primaryAction(ctx), ctx, output);
    return output;
}

bool Crew::startFlight(TimeMs now) {
    if (phase_ != FlightPhase::Idle) {
        return false;
    }
    resetFlight();
    phase_ = FlightPhase::Preflight;
    log(now, CrewEvent::Type::FlightStarted, std::string(toString(phase_)));
    return true;
}

std::optional<CrewOutput> Crew::performBriefing(BriefingKind kind, const BriefingValues& values, TimeMs now,
                                                const VariableReader& aircraft, Seat virtualSeat) {
    if (phase_ == FlightPhase::Idle) {
        return std::nullopt;
    }
    CrewOutput output;
    output.speech = sop_->briefingSpeech(kind, values, context(now, aircraft, virtualSeat));
    doneBriefings_.insert(kind);
    log(now, CrewEvent::Type::Briefing, kind == BriefingKind::Takeoff ? "Takeoff briefing" : "Approach briefing");
    return output;
}

void Crew::reset(TimeMs now) {
    resetFlight();
    phase_ = FlightPhase::Idle;
    log(now, CrewEvent::Type::FlightReset, "");
}

PrimaryAction Crew::nextPrimaryAction(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const {
    if (checklistRunner_.running() || isCheckRunning()) {
        return PrimaryAction::none();
    }
    return sop_->primaryAction(context(now, aircraft, virtualSeat));
}

std::optional<std::string> Crew::runningCheckId() const {
    for (const auto& check : checks_) {
        if (check->running()) {
            return check->id();
        }
    }
    return std::nullopt;
}

CrewEvents Crew::takeEvents() {
    CrewEvents events;
    events.swap(events_);
    return events;
}

bool Crew::isChecklistDone(const std::string& id) const {
    return doneChecklists_.contains(id);
}

bool Crew::isFlowDone(const std::string& id) const {
    return doneFlows_.contains(id);
}

bool Crew::isFlowStarted(const std::string& id) const {
    return startedFlows_.contains(id);
}

bool Crew::isCheckDone(const std::string& id) const {
    for (const auto& check : checks_) {
        if (check->id() == id) {
            return check->done();
        }
    }
    return false;
}

bool Crew::isCheckRunning() const {
    return std::any_of(checks_.begin(), checks_.end(), [](const auto& check) { return check->running(); });
}

bool Crew::isBriefingDone(BriefingKind kind) const {
    return doneBriefings_.contains(kind);
}

const ProcedureRunner* Crew::procedure(const std::string& id) const {
    for (const auto& runner : procedures_) {
        if (runner.id() == id) {
            return &runner;
        }
    }
    return nullptr;
}

bool Crew::busy() const {
    return checklistRunner_.running() || flowRunner_.busy() || isCheckRunning();
}

void Crew::resetProcedure(const std::string& id) {
    if (auto* runner = findProcedure(id)) {
        runner->reset();
    }
}

void Crew::completeProcedure(const std::string& id) {
    if (auto* runner = findProcedure(id)) {
        runner->complete();
    }
}

void Crew::forgetChecklist(const std::string& id) {
    doneChecklists_.erase(id);
}

void Crew::forgetCheck(const std::string& id) {
    if (auto* check = findCheck(id)) {
        check->reset();
    }
}

void Crew::forgetFlow(const std::string& id) {
    startedFlows_.erase(id);
    doneFlows_.erase(id);
}

SopContext Crew::context(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const {
    return SopContext{now, aircraft, *this, virtualSeat};
}

void Crew::enterPhase(FlightPhase phase, const SopContext& context, CrewOutput& output) {
    const FlightPhase previous = phase_;
    phase_ = phase;
    log(context.now, CrewEvent::Type::PhaseChanged, std::string(toString(phase)));
    if (phase == FlightPhase::Idle) {
        resetFlight();
    }
    output.append(sop_->onPhaseChanged(previous, phase, context, *this));
}

void Crew::executePrimary(const PrimaryAction& action, const SopContext& context, CrewOutput& output) {
    switch (action.kind) {
        case PrimaryAction::Kind::None: return;

        case PrimaryAction::Kind::RequestChecklist: {
            const auto* checklist = findChecklist(action.target);
            if (checklist == nullptr) {
                return;
            }
            log(context.now, CrewEvent::Type::ChecklistStarted, checklist->id);
            output.append(checklistRunner_.start(*checklist, context.virtualSeat, context.aircraft));
            if (const auto completed = checklistRunner_.takeCompleted()) {
                doneChecklists_.insert(*completed);
                log(context.now, CrewEvent::Type::ChecklistCompleted, *completed);
            }
            break;
        }

        case PrimaryAction::Kind::StartFlow:
            if (action.phrase) {
                output.say(Utterance::pf(*action.phrase));
            }
            startFlow(action.target, context.now);
            break;

        case PrimaryAction::Kind::StartCheck:
            if (auto* check = findCheck(action.target)) {
                log(context.now, CrewEvent::Type::CheckStarted, action.target);
                output.append(check->start());
            }
            break;

        case PrimaryAction::Kind::Order:
            if (auto* runner = findProcedure(action.target)) {
                log(context.now, CrewEvent::Type::Order, action.label);
                output.append(runner->input(CrewInput::Primary, context.aircraft));
            }
            break;
    }

    if (action.enterPhase && *action.enterPhase != phase_) {
        enterPhase(*action.enterPhase, context, output);
    }
}

void Crew::startFlow(const std::string& id, TimeMs now) {
    const auto it = std::find_if(flows_.begin(), flows_.end(),
                                 [&id](const FlowDefinition& definition) { return definition.flow.id == id; });
    if (it == flows_.end()) {
        return;
    }
    startedFlows_.insert(id);
    log(now, CrewEvent::Type::FlowStarted, it->flow.name);
    flowRunner_.start(it->flow, now);
}

void Crew::trackFlows() {
    for (const auto& id : startedFlows_) {
        if (!flowRunner_.isPendingOrRunning(id)) {
            doneFlows_.insert(id);
        }
    }
}

void Crew::resetFlight() {
    checklistRunner_ = ChecklistRunner();
    flowRunner_.cancel();
    doneChecklists_.clear();
    startedFlows_.clear();
    doneFlows_.clear();
    doneBriefings_.clear();
    for (auto& runner : procedures_) {
        runner.reset();
    }
    for (const auto& id : sop_->initiallyCompletedProcedures()) {
        completeProcedure(id);
    }
    for (auto& check : checks_) {
        check->reset();
    }
    for (auto& monitor : monitors_) {
        monitor->reset();
    }
}

void Crew::log(TimeMs time, CrewEvent::Type type, std::string text) {
    events_.push_back(CrewEvent{time, type, std::move(text)});
}

ProcedureRunner* Crew::findProcedure(const std::string& id) {
    for (auto& runner : procedures_) {
        if (runner.id() == id) {
            return &runner;
        }
    }
    return nullptr;
}

InteractiveCheck* Crew::findCheck(const std::string& id) {
    for (auto& check : checks_) {
        if (check->id() == id) {
            return check.get();
        }
    }
    return nullptr;
}

const Checklist* Crew::findChecklist(const std::string& id) const {
    for (const auto& checklist : checklists_) {
        if (checklist.id == id) {
            return &checklist;
        }
    }
    return nullptr;
}

}  // namespace vc::domain
