#pragma once

#include <optional>
#include <string>

#include "Checklist.h"

namespace vc::domain {

/** Step of the checklist being read, for the UI */
enum class ChecklistStep {
    /** No checklist is being read */
    None,
    /** The pilot monitoring read the challenge, the pilot flying responds with the primary button */
    AwaitingResponse,
    /** The pilot monitoring found a discrepancy and waits until it is corrected (or the pilot flying responds again) */
    Discrepancy,
};

/**
 * Reads a checklist: the pilot monitoring reads each challenge. Items of the pilot flying are answered with the primary
 * button, items of the pilot monitoring are answered by the virtual crew member once verified. For the items of both
 * pilots, the pilot flying responds first, then the pilot monitoring with the same words once verified. A discrepancy is
 * announced ("please check"), the reading goes on once corrected. The secondary button stops the checklist.
 */
class ChecklistRunner {
public:
    explicit ChecklistRunner(PhraseId discrepancyPhrase = "pleaseCheck");

    /** The pilot flying requests the checklist; the pilot monitoring reads the first items */
    CrewOutput start(Checklist checklist, Seat virtualSeat, const VariableReader& aircraft);

    /** Goes on once a discrepancy is corrected */
    CrewOutput update(const VariableReader& aircraft);

    CrewOutput input(CrewInput input, const VariableReader& aircraft);

    [[nodiscard]] bool running() const { return checklist_.has_value(); }
    [[nodiscard]] ChecklistStep step() const { return running() ? step_ : ChecklistStep::None; }
    [[nodiscard]] bool awaitingResponse() const { return step() != ChecklistStep::None; }
    [[nodiscard]] std::optional<std::string> currentChecklistId() const;
    [[nodiscard]] std::optional<std::string> currentChecklistName() const;
    [[nodiscard]] std::optional<std::string> currentItemName() const;
    [[nodiscard]] std::size_t itemIndex() const { return itemIndex_; }

    /**
     * What the pilot flying says now to respond to the item being read (e.g. {"flapsFive", "greenLight"}), empty if
     * no response is expected from him
     */
    [[nodiscard]] std::vector<PhraseId> expectedResponse(const VariableReader& aircraft) const;

    /** The other ways the captain can say the response to the item being read (see ChecklistItem), may be empty */
    [[nodiscard]] std::vector<std::string> expectedAlternatives(const VariableReader& aircraft) const;

    /** The checklist completed since the last call, if any */
    std::optional<std::string> takeCompleted();

private:
    /** Reads the items from the current one until one waits for the pilot flying or a correction */
    void readItems(const VariableReader& aircraft, CrewOutput& output);
    void respond(const ChecklistItem& item, CrewRole role, const VariableReader& aircraft, CrewOutput& output) const;
    void nextItem();
    [[nodiscard]] CrewRole roleOf(Responder responder) const;
    [[nodiscard]] static bool verified(const ChecklistItem& item, const VariableReader& aircraft);

    PhraseId discrepancyPhrase_;
    std::optional<Checklist> checklist_;
    Seat virtualSeat_ = Seat::FirstOfficer;
    std::size_t itemIndex_ = 0;
    ChecklistStep step_ = ChecklistStep::None;
    /** For the items of both pilots: the pilot flying has responded, the pilot monitoring confirms once verified */
    bool pilotFlyingResponded_ = false;
    std::optional<std::string> completed_;
};

}  // namespace vc::domain
