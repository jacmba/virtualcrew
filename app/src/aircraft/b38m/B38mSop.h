#pragma once

#include "domain/Sop.h"

namespace vc::b38m {

/**
 * Boeing 737 MAX SOP for the Asobo 737 MAX 8. The user is the pilot flying, the virtual crew member the pilot
 * monitoring (the first officer when the user sits in the left seat).
 *
 * The primary button does the next thing of the SOP, in this order: "Clear on the left" (taxi lights) after the before
 * taxi checklist, request the checklist available, start the flight control check before taxi, start the line-up at
 * the holding point, give the next order of the active procedure (engine start, takeoff, approach, go-around).
 */
class B38mSop final : public domain::Sop {
public:
    [[nodiscard]] std::optional<domain::FlightPhase> nextPhase(const domain::SopContext& context) const override;
    domain::CrewOutput onPhaseChanged(domain::FlightPhase from, domain::FlightPhase to,
                                      const domain::SopContext& context,
                                      domain::CrewControl& control) const override;

    [[nodiscard]] std::vector<domain::FlightPhase> phaseSequence() const override;
    void onPhaseForced(domain::FlightPhase from, domain::FlightPhase to, const domain::SopContext& context,
                       domain::CrewControl& control) const override;

    [[nodiscard]] domain::TimeMs preflightDurationMs() const override;
    [[nodiscard]] std::vector<domain::PreflightEvent> preflightSchedule() const override;

    [[nodiscard]] std::vector<domain::Procedure> procedures() const override;
    [[nodiscard]] std::vector<std::string> initiallyCompletedProcedures() const override;
    [[nodiscard]] bool isProcedureActive(const std::string& id, const domain::SopContext& context) const override;

    [[nodiscard]] std::vector<domain::FlowDefinition> flows() const override;
    [[nodiscard]] std::vector<domain::Checklist> checklists() const override;
    [[nodiscard]] std::vector<std::unique_ptr<domain::InteractiveCheck>> createChecks() const override;
    [[nodiscard]] std::vector<std::unique_ptr<domain::CalloutMonitor>> createMonitors() const override;

    [[nodiscard]] domain::PrimaryAction primaryAction(const domain::SopContext& context) const override;
    [[nodiscard]] std::optional<std::string> activeOrderProcedure(const domain::SopContext& context) const override;
    /** The approach orders (gear down, the next flaps) in any order during the approach, by voice */
    [[nodiscard]] std::optional<std::string> freeOrderProcedure(const domain::SopContext& context) const override;
    /** Gear down on the final approach until the touchdown */
    [[nodiscard]] bool goAroundAvailable(const domain::SopContext& context) const override;
    [[nodiscard]] std::vector<domain::PhraseId> goAroundPhrases() const override;
    [[nodiscard]] bool minimumsContinueAvailable(const domain::SopContext& context) const override;
    [[nodiscard]] domain::BriefingValues briefingVariables(domain::BriefingKind kind,
                                                           domain::BriefingValues values) const override;
    [[nodiscard]] domain::Utterances briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values,
                                                    const domain::SopContext& context) const override;
    [[nodiscard]] domain::Utterances spokenBriefingStart(domain::BriefingKind kind,
                                                         const domain::SopContext& context) const override;

    /** The checklist the pilot flying can request now, empty if none */
    [[nodiscard]] static std::optional<std::string> availableChecklist(const domain::SopContext& context);
};

}  // namespace vc::b38m
