#pragma once

#include <memory>

#include "application/ports/CabinPanelPort.h"
#include "domain/Sop.h"

namespace vc::a32x {

/**
 * Airbus A320 family SOP for the Fenix A32X. The user is the pilot flying, the virtual crew member the pilot
 * monitoring: the flows of the pilot monitoring, the takeoff / approach / go-around procedures and callouts, the flight
 * control check, the normal checklists and the shared cabin crew. The engine start is the user's: the phases follow it.
 * The briefings (briefing/A32xBriefing.h) publish V1/VR/V2, CONF, packs, autobrake and last flight for the SOP.
 */
class A32xSop final : public domain::Sop {
public:
    /** `cabinPanel`: the FAP of the Fenix for the CABIN READY of the flight attendant (none: nothing is pressed) */
    explicit A32xSop(std::shared_ptr<app::CabinPanelPort> cabinPanel = nullptr) : cabinPanel_(std::move(cabinPanel)) {}

    [[nodiscard]] std::optional<domain::FlightPhase> nextPhase(const domain::SopContext& context) const override;
    domain::CrewOutput onPhaseChanged(domain::FlightPhase from, domain::FlightPhase to,
                                      const domain::SopContext& context,
                                      domain::CrewControl& control) const override;

    [[nodiscard]] std::vector<domain::FlightPhase> phaseSequence() const override;
    [[nodiscard]] domain::TimeMs preflightDurationMs() const override;
    [[nodiscard]] std::vector<domain::PreflightEvent> preflightSchedule() const override;

    void onPhaseForced(domain::FlightPhase from, domain::FlightPhase to, const domain::SopContext& context,
                       domain::CrewControl& control) const override;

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
    [[nodiscard]] bool minimumsContinueAvailable(const domain::SopContext& context) const override;
    [[nodiscard]] domain::BriefingValues briefingVariables(domain::BriefingKind kind,
                                                           domain::BriefingValues values) const override;
    [[nodiscard]] domain::Utterances briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values,
                                                    const domain::SopContext& context) const override;

    /** The checklist the pilot flying can request now, empty if none */
    [[nodiscard]] static std::optional<std::string> availableChecklist(const domain::SopContext& context);

private:
    std::shared_ptr<app::CabinPanelPort> cabinPanel_;
};

}  // namespace vc::a32x
