#pragma once

#include "domain/Sop.h"

namespace vc::b38m {

/**
 * Boeing 737 MAX SOP for the Asobo 737 MAX 8. The user is the pilot flying, the virtual crew member the pilot
 * monitoring.
 *
 * Skeleton: flight phases and the takeoff procedure. Flows, checklists, approach and go-around follow.
 */
class B38mSop final : public domain::Sop {
public:
    [[nodiscard]] std::optional<domain::FlightPhase> nextPhase(const domain::SopContext& context) const override;
    domain::CrewOutput onPhaseChanged(domain::FlightPhase from, domain::FlightPhase to,
                                      const domain::SopContext& context,
                                      domain::CrewControl& control) const override;

    [[nodiscard]] std::vector<domain::Procedure> procedures() const override;
    [[nodiscard]] bool isProcedureActive(const std::string& id, const domain::SopContext& context) const override;

    [[nodiscard]] std::vector<domain::FlowDefinition> flows() const override { return {}; }
    [[nodiscard]] std::vector<domain::Checklist> checklists() const override { return {}; }
    [[nodiscard]] std::vector<std::unique_ptr<domain::InteractiveCheck>> createChecks() const override {
        return {};
    }
    [[nodiscard]] std::vector<std::unique_ptr<domain::CalloutMonitor>> createMonitors() const override {
        return {};
    }

    [[nodiscard]] domain::PrimaryAction primaryAction(const domain::SopContext& context) const override;
    [[nodiscard]] std::optional<std::string> activeOrderProcedure(const domain::SopContext& context) const override;
    [[nodiscard]] domain::Utterances briefingSpeech(domain::BriefingKind kind, const domain::BriefingValues& values,
                                                    const domain::SopContext& context) const override;
};

}  // namespace vc::b38m
