#include "ChecklistRunner.h"

namespace vc::domain {

ChecklistRunner::ChecklistRunner(PhraseId discrepancyPhrase) : discrepancyPhrase_(std::move(discrepancyPhrase)) {}

CrewOutput ChecklistRunner::start(Checklist checklist, Seat virtualSeat, const VariableReader& aircraft) {
    CrewOutput output;
    output.say(Utterance::pf(checklist.request));
    checklist_ = std::move(checklist);
    virtualSeat_ = virtualSeat;
    itemIndex_ = 0;
    pilotFlyingResponded_ = false;
    readItems(aircraft, output);
    return output;
}

CrewOutput ChecklistRunner::update(const VariableReader& aircraft) {
    CrewOutput output;
    if (running() && step_ == ChecklistStep::Discrepancy && verified(checklist_->items[itemIndex_], aircraft)) {
        const auto& item = checklist_->items[itemIndex_];
        // corrected: the pilot monitoring gives (or confirms) the response and goes on
        const bool pilotMonitoringItem = roleOf(item.responder) == CrewRole::PilotMonitoring;
        const bool bothConfirm = item.responder == Responder::Both && pilotFlyingResponded_;
        if (pilotMonitoringItem || bothConfirm) {
            respond(item, CrewRole::PilotMonitoring, aircraft, output);
        }
        nextItem();
        readItems(aircraft, output);
    }
    return output;
}

CrewOutput ChecklistRunner::input(CrewInput input, const VariableReader& aircraft) {
    CrewOutput output;
    if (!running()) {
        return output;
    }
    if (input == CrewInput::Secondary) {
        if (step_ == ChecklistStep::Discrepancy) {
            // the item cannot be verified (e.g. a switch not read correctly): it is skipped, the reading goes on
            nextItem();
            readItems(aircraft, output);
            return output;
        }
        checklist_.reset();
        step_ = ChecklistStep::None;
        return output;
    }

    const auto& item = checklist_->items[itemIndex_];
    const bool both = item.responder == Responder::Both;
    if (roleOf(item.responder) == CrewRole::PilotMonitoring && !both) {
        // an item of the pilot monitoring being corrected: the pilot flying cannot answer it
        return output;
    }

    respond(item, CrewRole::PilotFlying, aircraft, output);
    pilotFlyingResponded_ = true;
    if (!verified(item, aircraft)) {
        output.say(Utterance::pm(discrepancyPhrase_));
        step_ = ChecklistStep::Discrepancy;
        return output;
    }
    if (both) {
        respond(item, CrewRole::PilotMonitoring, aircraft, output);
    }
    nextItem();
    readItems(aircraft, output);
    return output;
}

std::optional<std::string> ChecklistRunner::currentChecklistId() const {
    return checklist_ ? std::optional(checklist_->id) : std::nullopt;
}

std::optional<std::string> ChecklistRunner::currentChecklistName() const {
    return checklist_ ? std::optional(checklist_->name) : std::nullopt;
}

std::optional<std::string> ChecklistRunner::currentItemName() const {
    if (!checklist_ || itemIndex_ >= checklist_->items.size()) {
        return std::nullopt;
    }
    return checklist_->items[itemIndex_].name;
}

std::vector<PhraseId> ChecklistRunner::expectedResponse(const VariableReader& aircraft) const {
    if (!running() || itemIndex_ >= checklist_->items.size()) {
        return {};
    }
    const auto& item = checklist_->items[itemIndex_];
    const bool both = item.responder == Responder::Both;
    if ((roleOf(item.responder) == CrewRole::PilotMonitoring && !both) || !item.response) {
        return {};  // the item is answered by the pilot monitoring
    }
    return item.response(aircraft);
}

std::vector<std::string> ChecklistRunner::expectedAlternatives(const VariableReader& aircraft) const {
    if (expectedResponse(aircraft).empty()) {
        return {};
    }
    const auto& item = checklist_->items[itemIndex_];
    return item.spokenAlternatives ? item.spokenAlternatives(aircraft) : std::vector<std::string>{};
}

std::optional<std::string> ChecklistRunner::takeCompleted() {
    auto completed = std::move(completed_);
    completed_.reset();
    return completed;
}

void ChecklistRunner::readItems(const VariableReader& aircraft, CrewOutput& output) {
    while (checklist_ && itemIndex_ < checklist_->items.size()) {
        const auto& item = checklist_->items[itemIndex_];
        output.say(Utterance::pm(item.challenge));
        if (roleOf(item.responder) == CrewRole::PilotMonitoring && item.responder != Responder::Both) {
            if (!verified(item, aircraft)) {
                // the pilot monitoring corrects it (or the user does), the reading goes on once verified
                step_ = ChecklistStep::Discrepancy;
                return;
            }
            respond(item, CrewRole::PilotMonitoring, aircraft, output);
            nextItem();
            continue;
        }
        step_ = ChecklistStep::AwaitingResponse;
        return;
    }

    if (checklist_) {
        output.say(Utterance::pm(checklist_->complete));
        completed_ = checklist_->id;
        checklist_.reset();
        step_ = ChecklistStep::None;
    }
}

void ChecklistRunner::respond(const ChecklistItem& item, CrewRole role, const VariableReader& aircraft,
                              CrewOutput& output) const {
    if (!item.response) {
        return;
    }
    const auto phrases = item.response(aircraft);
    for (std::size_t i = 0; i < phrases.size(); ++i) {
        Utterance utterance{role, phrases[i], std::nullopt, {}};
        if (i + 1 < phrases.size()) {
            // the parts of a composed response follow each other
            utterance.pauseAfterMs = 50;
        }
        output.say(std::move(utterance));
    }
}

void ChecklistRunner::nextItem() {
    ++itemIndex_;
    pilotFlyingResponded_ = false;
    step_ = ChecklistStep::None;
}

CrewRole ChecklistRunner::roleOf(Responder responder) const {
    switch (responder) {
        case Responder::PilotFlying:
        case Responder::Both: return CrewRole::PilotFlying;
        case Responder::PilotMonitoring: return CrewRole::PilotMonitoring;
        case Responder::Captain:
            return virtualSeat_ == Seat::Captain ? CrewRole::PilotMonitoring : CrewRole::PilotFlying;
        case Responder::FirstOfficer:
            return virtualSeat_ == Seat::FirstOfficer ? CrewRole::PilotMonitoring : CrewRole::PilotFlying;
    }
    return CrewRole::PilotFlying;
}

bool ChecklistRunner::verified(const ChecklistItem& item, const VariableReader& aircraft) {
    return !item.verify || item.verify(aircraft);
}

}  // namespace vc::domain
