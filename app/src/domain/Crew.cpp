#include "Crew.h"

#include <algorithm>
#include <exception>
#include <functional>
#include <limits>

namespace vc::domain {

namespace {

/** Guard against a SOP whose phase transitions loop */
constexpr int MAX_PHASE_CHANGES_PER_UPDATE = 8;

/** Longest time step of the preflight countdown: the countdown stops while the simulation is paused */
constexpr TimeMs MAX_PREFLIGHT_STEP_MS = 1000;

constexpr std::string_view BRIEFING_PREFIX = "VC:BRIEFING:";
constexpr std::string_view CHECK_DONE_PREFIX = "VC:CHECK_DONE:";

/**
 * The aircraft with the state of the crew: the values of the briefings performed ("VC:BRIEFING:...") and the checks
 * done ("VC:CHECK_DONE:<id>", 1 or 0)
 */
class CrewReader final : public VariableReader {
public:
    CrewReader(const VariableReader& aircraft, const std::map<BriefingKind, BriefingValues>& briefings,
               std::function<bool(const std::string&)> checkDone)
        : aircraft_(aircraft), briefings_(briefings), checkDone_(std::move(checkDone)) {}

    [[nodiscard]] double read(std::string_view name) const override {
        if (name.starts_with(CHECK_DONE_PREFIX)) {
            return checkDone_(std::string(name.substr(CHECK_DONE_PREFIX.size()))) ? 1.0 : 0.0;
        }
        if (!name.starts_with(BRIEFING_PREFIX)) {
            return aircraft_.read(name);
        }
        for (const auto& [kind, values] : briefings_) {
            const std::string prefix = briefingVariable(kind, "");
            if (name.starts_with(prefix)) {
                const auto it = values.find(std::string(name.substr(prefix.size())));
                if (it == values.end()) {
                    break;
                }
                try {
                    return std::stod(it->second);
                } catch (const std::exception&) {
                    break;
                }
            }
        }
        return std::numeric_limits<double>::quiet_NaN();
    }

    [[nodiscard]] std::optional<std::string> text(std::string_view name) const override { return aircraft_.text(name); }

private:
    const VariableReader& aircraft_;
    const std::map<BriefingKind, BriefingValues>& briefings_;
    std::function<bool(const std::string&)> checkDone_;
};

}  // namespace

std::string briefingVariable(BriefingKind kind, const std::string& key) {
    return std::string(BRIEFING_PREFIX) + (kind == BriefingKind::Takeoff ? "TAKEOFF:" : "APPROACH:") + key;
}

Crew::Crew(std::unique_ptr<Sop> sop) : sop_(std::move(sop)) {
    for (auto& procedure : sop_->procedures()) {
        procedures_.emplace_back(std::move(procedure));
    }
    flows_ = sop_->flows();
    checklists_ = sop_->checklists();
    checks_ = sop_->createChecks();
    monitors_ = sop_->createMonitors();
    preflightSchedule_ = sop_->preflightSchedule();
    std::stable_sort(preflightSchedule_.begin(), preflightSchedule_.end(),
                     [](const PreflightEvent& a, const PreflightEvent& b) { return a.atMs < b.atMs; });
    resetFlight();
}

CrewOutput Crew::update(TimeMs now, const VariableReader& simulator, Seat virtualSeat, bool speaking) {
    CrewOutput output;
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    const auto ctx = context(now, aircraft, virtualSeat);

    // the checklist finished earlier is complete once its last phrase has been said
    if (!speaking) {
        commitCompletedChecklist(now);
    }

    // the procedures make their callouts in the phases they belong to
    for (auto& runner : procedures_) {
        if (sop_->isProcedureActive(runner.id(), ctx)) {
            output.append(runner.update(aircraft));
        }
    }

    updatePreflight(now);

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
    output.append(flowRunner_.update(now, aircraft, speaking));
    trackFlows();

    for (auto& check : checks_) {
        if (check->running()) {
            output.append(check->update(ctx));
        }
        // the check may leave a note for the log (also the one that has just ended)
        if (auto note = check->takeNote(); !note.empty()) {
            log(now, CrewEvent::Type::Note, std::move(note));
        }
    }

    output.append(checklistRunner_.update(aircraft));
    collectCompletedChecklist();

    for (auto& monitor : monitors_) {
        auto said = monitor->update(ctx);
        if (!said.speech.empty()) {
            // something happens (the flight attendant at the door, the dispatcher with the load sheet): the time of the
            // preflight is no longer accelerated, the captain must not miss it
            preflightAccelerated_ = false;
        }
        output.append(std::move(said));
    }
    return output;
}

CrewOutput Crew::handle(CrewInput input, TimeMs now, const VariableReader& simulator, Seat virtualSeat) {
    CrewOutput output;
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    const auto ctx = context(now, aircraft, virtualSeat);

    if (input == CrewInput::Secondary && sop_->goAroundAvailable(ctx) &&
        !(checklistRunner_.running() && checklistRunner_.step() == ChecklistStep::Discrepancy)) {
        return callGoAround(ctx);
    }

    if (checklistRunner_.running()) {
        // the secondary button skips an item in discrepancy, otherwise it stops the checklist
        if (input == CrewInput::Secondary && checklistRunner_.step() != ChecklistStep::Discrepancy) {
            log(now, CrewEvent::Type::ChecklistStopped, checklistRunner_.currentChecklistId().value_or(""));
        }
        output.append(checklistRunner_.input(input, aircraft));
        collectCompletedChecklist();
        return output;
    }

    if (completingChecklist_) {
        return output;  // the pilot monitoring is still announcing the end of the checklist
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

std::vector<Crew::FreeOrder> Crew::freeOrders(TimeMs now, const VariableReader& simulator, Seat virtualSeat) const {
    std::vector<FreeOrder> orders;
    if (checklistRunner_.running() || completingChecklist_ || isCheckRunning()) {
        return orders;
    }
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    const auto id = sop_->freeOrderProcedure(context(now, aircraft, virtualSeat));
    const auto* runner = id ? procedure(*id) : nullptr;
    if (runner == nullptr) {
        return orders;
    }
    for (auto& order : runner->freeOrders(aircraft)) {
        orders.push_back({*id, std::move(order.id), std::move(order.phrase)});
    }
    return orders;
}

CrewOutput Crew::giveFreeOrder(const std::string& procedureId, const std::string& id, TimeMs now,
                               const VariableReader& simulator, Seat virtualSeat) {
    CrewOutput output;
    const auto offered = freeOrders(now, simulator, virtualSeat);
    if (std::none_of(offered.begin(), offered.end(),
                     [&](const FreeOrder& order) { return order.procedure == procedureId && order.id == id; })) {
        return output;
    }
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    if (auto* runner = findProcedure(procedureId)) {
        output = runner->giveFreeOrder(id, aircraft);
        if (!output.empty()) {
            log(now, CrewEvent::Type::Order, id);
        }
    }
    return output;
}

bool Crew::goAroundAvailable(TimeMs now, const VariableReader& simulator, Seat virtualSeat) const {
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    return phase_ != FlightPhase::Idle && sop_->goAroundAvailable(context(now, aircraft, virtualSeat));
}

CrewOutput Crew::goAround(TimeMs now, const VariableReader& simulator, Seat virtualSeat) {
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    const auto ctx = context(now, aircraft, virtualSeat);
    if (!sop_->goAroundAvailable(ctx)) {
        return {};
    }
    return callGoAround(ctx);
}

CrewOutput Crew::callGoAround(const SopContext& ctx) {
    CrewOutput output;
    // whatever the crew was doing (the landing checklist, a flow of the final approach) is over
    checklistRunner_ = ChecklistRunner();
    completingChecklist_.reset();
    flowRunner_.cancel();
    log(ctx.now, CrewEvent::Type::Order, "Go around");
    enterPhase(FlightPhase::GoAround, ctx, output);
    if (auto* runner = findProcedure(sop_->goAroundProcedureId())) {
        auto order = runner->giveCurrentOrder(ctx.aircraft);
        if (order.empty()) {
            // the flaps are in the go-around position already: the pilot monitoring only acknowledges
            const auto phrases = sop_->goAroundPhrases();
            if (!phrases.empty()) {
                order.say(Utterance::pf(phrases.front()));
            }
            order.say(Utterance::pm("check"));
        }
        output.append(std::move(order));
    }
    return output;
}

bool Crew::minimumsContinueAvailable(TimeMs now, const VariableReader& simulator, Seat virtualSeat) const {
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    return phase_ != FlightPhase::Idle && sop_->minimumsContinueAvailable(context(now, aircraft, virtualSeat));
}

CrewOutput Crew::continueAtMinimums(TimeMs now, const VariableReader& simulator, Seat virtualSeat) {
    CrewOutput output;
    if (!minimumsContinueAvailable(now, simulator, virtualSeat)) {
        return output;
    }
    log(now, CrewEvent::Type::Order, "Continue");
    output.say(Utterance::pf("minimumsContinue"));
    output.say(Utterance::pm("check"));
    return output;
}

bool Crew::startFlight(TimeMs now) {
    if (phase_ != FlightPhase::Idle) {
        return false;
    }
    resetFlight();
    phase_ = FlightPhase::Preflight;
    preflightRemainingMs_ = sop_->preflightDurationMs();
    lastUpdate_ = now;
    log(now, CrewEvent::Type::FlightStarted, std::string(toString(phase_)));
    return true;
}

bool Crew::togglePreflightAcceleration() {
    if (phase_ != FlightPhase::Preflight || busy() || preflightRemainingMs_ == 0) {
        return false;
    }
    preflightAccelerated_ = !preflightAccelerated_;
    return true;
}

Utterances Crew::spokenBriefingStart(BriefingKind kind, TimeMs now, const VariableReader& simulator, Seat virtualSeat) {
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    return sop_->spokenBriefingStart(kind, context(now, aircraft, virtualSeat));
}

std::optional<CrewOutput> Crew::performBriefing(BriefingKind kind, const BriefingValues& values, TimeMs now,
                                                const VariableReader& simulator, Seat virtualSeat, bool spokenByUser) {
    if (phase_ == FlightPhase::Idle) {
        return std::nullopt;
    }
    briefings_[kind] = sop_->briefingVariables(kind, values);
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    CrewOutput output;
    if (!spokenByUser) {
        output.speech = sop_->briefingSpeech(kind, values, context(now, aircraft, virtualSeat));
    }
    doneBriefings_.insert(kind);
    log(now, CrewEvent::Type::Briefing, kind == BriefingKind::Takeoff ? "Takeoff briefing" : "Approach briefing");
    return output;
}

std::optional<CrewOutput> Crew::stepPhase(int direction, TimeMs now, const VariableReader& simulator,
                                          Seat virtualSeat) {
    if (phase_ == FlightPhase::Idle || (direction != -1 && direction != 1)) {
        return std::nullopt;
    }
    const auto sequence = sop_->phaseSequence();
    std::optional<FlightPhase> target;
    const auto it = std::find(sequence.begin(), sequence.end(), phase_);
    if (it != sequence.end()) {
        if (direction < 0 && it != sequence.begin()) {
            target = *(it - 1);
        } else if (direction > 0 && it + 1 != sequence.end()) {
            target = *(it + 1);
        }
    } else {
        // the phase is not in the sequence (e.g. go-around): the nearest one in the requested direction
        for (const auto phase : sequence) {
            const bool beyond = direction < 0 ? phase < phase_ : phase > phase_;
            if (beyond && (!target || (direction < 0 ? phase > *target : phase < *target))) {
                target = phase;
            }
        }
    }
    if (!target) {
        return std::nullopt;
    }

    CrewOutput output;
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    const auto ctx = context(now, aircraft, virtualSeat);
    const FlightPhase from = phase_;

    // whatever the crew was doing belongs to the phase left
    checklistRunner_ = ChecklistRunner();
    completingChecklist_.reset();
    flowRunner_.cancel();
    for (auto& check : checks_) {
        if (check->running()) {
            check->reset();
        }
    }

    enterPhase(*target, ctx, output, true);
    if (*target == FlightPhase::Preflight) {
        // back to the cockpit preparation: the countdown starts again (it would be over at once otherwise)
        preflightRemainingMs_ = sop_->preflightDurationMs();
        preflightAccelerated_ = false;
        startedPreflightEvents_ = 0;
    }
    sop_->onPhaseForced(from, *target, ctx, *this);
    trackFlows();
    return output;
}

void Crew::reset(TimeMs now) {
    resetFlight();
    phase_ = FlightPhase::Idle;
    log(now, CrewEvent::Type::FlightReset, "");
}

PrimaryAction Crew::nextPrimaryAction(TimeMs now, const VariableReader& simulator, Seat virtualSeat) const {
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    if (checklistRunner_.running() || completingChecklist_ || isCheckRunning()) {
        return PrimaryAction::none();
    }
    return sop_->primaryAction(context(now, aircraft, virtualSeat));
}

std::vector<PhraseId> Crew::primarySpeech(TimeMs now, const VariableReader& simulator, Seat virtualSeat) const {
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    if (checklistRunner_.running()) {
        return checklistRunner_.expectedResponse(aircraft);
    }
    if (completingChecklist_ || isCheckRunning()) {
        return {};
    }
    const auto action = sop_->primaryAction(context(now, aircraft, virtualSeat));
    switch (action.kind) {
        case PrimaryAction::Kind::RequestChecklist:
            if (const auto* checklist = findChecklist(action.target)) {
                return {checklist->request};
            }
            return {};
        case PrimaryAction::Kind::StartFlow:
            if (action.phrase) {
                return {*action.phrase};
            }
            return {};
        case PrimaryAction::Kind::Order:
            if (const auto* runner = procedure(action.target)) {
                if (const auto phrase = runner->nextOrderPhrase(aircraft)) {
                    return {*phrase};
                }
            }
            return {};
        case PrimaryAction::Kind::StartCheck:
        case PrimaryAction::Kind::None: break;
    }
    return {};
}

std::vector<std::string> Crew::primarySpeechAlternatives(const VariableReader& simulator) const {
    const CrewReader aircraft(simulator, briefings_, [this](const std::string& id) { return isCheckDone(id); });
    return checklistRunner_.expectedAlternatives(aircraft);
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

bool Crew::isPreflightComplete() const {
    return preflightRemainingMs_ == 0 && startedPreflightEvents_ >= preflightSchedule_.size() && !flowRunner_.busy();
}

TimeMs Crew::preflightElapsedMs() const {
    return phase_ == FlightPhase::Preflight ? sop_->preflightDurationMs() - preflightRemainingMs_ : 0;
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
    return checklistRunner_.running() || completingChecklist_ || flowRunner_.busy() || isCheckRunning();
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

void Crew::completeChecklist(const std::string& id) {
    doneChecklists_.insert(id);
}

void Crew::completeFlow(const std::string& id) {
    startedFlows_.insert(id);
    doneFlows_.insert(id);
}

void Crew::completeCheck(const std::string& id) {
    if (auto* check = findCheck(id)) {
        check->skip();
    }
}

SopContext Crew::context(TimeMs now, const VariableReader& aircraft, Seat virtualSeat) const {
    return SopContext{now, aircraft, *this, virtualSeat};
}

void Crew::enterPhase(FlightPhase phase, const SopContext& context, CrewOutput& output, bool forced) {
    const FlightPhase previous = phase_;
    phase_ = phase;
    if (previous == FlightPhase::Preflight) {
        // the preflight ends, e.g. the takeoff is started without waiting for the countdown
        preflightRemainingMs_ = 0;
        preflightAccelerated_ = false;
        startedPreflightEvents_ = preflightSchedule_.size();
    }
    log(context.now, forced ? CrewEvent::Type::PhaseForced : CrewEvent::Type::PhaseChanged,
        std::string(toString(phase)));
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
            collectCompletedChecklist();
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
                // a repeated order which is not possible yet is not answered nor logged again
                auto answer = runner->input(CrewInput::Primary, context.aircraft);
                if (!answer.empty()) {
                    log(context.now, CrewEvent::Type::Order, action.label);
                    output.append(std::move(answer));
                }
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

void Crew::updatePreflight(TimeMs now) {
    const TimeMs delta = lastUpdate_ ? std::clamp<TimeMs>(now - *lastUpdate_, 0, MAX_PREFLIGHT_STEP_MS) : 0;
    lastUpdate_ = now;
    if (phase_ != FlightPhase::Preflight) {
        return;
    }
    if (busy()) {
        // the crew members work at their pace: the time is not accelerated while they do something
        preflightAccelerated_ = false;
    }
    const TimeMs rate = preflightAccelerated_ ? PREFLIGHT_ACCELERATION : 1;
    preflightRemainingMs_ = std::max<TimeMs>(0, preflightRemainingMs_ - delta * rate);
    if (preflightRemainingMs_ == 0) {
        preflightAccelerated_ = false;
    }

    const TimeMs elapsed = sop_->preflightDurationMs() - preflightRemainingMs_;
    while (startedPreflightEvents_ < preflightSchedule_.size() &&
           preflightSchedule_[startedPreflightEvents_].atMs <= elapsed) {
        startFlow(preflightSchedule_[startedPreflightEvents_].flowId, now);
        ++startedPreflightEvents_;
    }
}

void Crew::collectCompletedChecklist() {
    if (const auto completed = checklistRunner_.takeCompleted()) {
        completingChecklist_ = *completed;
    }
}

void Crew::commitCompletedChecklist(TimeMs now) {
    if (completingChecklist_) {
        doneChecklists_.insert(*completingChecklist_);
        log(now, CrewEvent::Type::ChecklistCompleted, *completingChecklist_);
        completingChecklist_.reset();
    }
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
    completingChecklist_.reset();
    flowRunner_.cancel();
    doneChecklists_.clear();
    startedFlows_.clear();
    doneFlows_.clear();
    doneBriefings_.clear();
    briefings_.clear();
    preflightRemainingMs_ = 0;
    preflightAccelerated_ = false;
    startedPreflightEvents_ = 0;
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
