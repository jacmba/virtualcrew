#pragma once

#include <memory>

#include "application/AircraftModule.h"
#include "application/ports/CabinPanelPort.h"

namespace vc::a32x {

/** Fenix A320 family V3 (A319, A320, A321), Airbus SOP */
class A32xModule final : public app::AircraftModule {
public:
    /**
     * `cabinPanel`: the FAP of the Fenix (its gateway), injected by the composition root; none in the tests that do not
     * need it. The 737 module has no such port.
     */
    explicit A32xModule(std::shared_ptr<app::CabinPanelPort> cabinPanel = nullptr) : cabinPanel_(std::move(cabinPanel)) {}

    [[nodiscard]] std::string id() const override { return "a32x"; }
    [[nodiscard]] std::string displayName() const override { return "Airbus A320 family (Fenix)"; }
    /**
     * The Fenix title contains "Fenix" and the variant ("FenixA320 CFM SL", "FenixA319 IAE SL"...). The ATC strings alone
     * are not enough: other A320 add-ons share them.
     */
    [[nodiscard]] bool matches(const app::AircraftIdentity& aircraft) const override;
    [[nodiscard]] std::vector<app::VariableSpec> variables() const override;
    [[nodiscard]] std::unique_ptr<domain::Sop> createSop() const override;
    [[nodiscard]] std::vector<app::TestAction> testActions() const override;
    [[nodiscard]] std::vector<app::BriefingField> briefingFields(domain::BriefingKind kind,
                                                                 const domain::VariableReader& aircraft) const override;
    [[nodiscard]] bool understandsSpokenBriefing() const override { return true; }
    [[nodiscard]] bool understandsAutoflight() const override { return true; }
    [[nodiscard]] bool gearSelectedUp(const domain::VariableReader& aircraft) const override;
    [[nodiscard]] domain::AutoflightPlan planAutoflight(const domain::AutoflightOrder& order,
                                                        const domain::VariableReader& aircraft,
                                                        bool correction) const override;
    [[nodiscard]] domain::BriefingValues parseSpokenBriefing(domain::BriefingKind kind, std::string_view transcript,
                                                             std::string_view language) const override;

private:
    std::shared_ptr<app::CabinPanelPort> cabinPanel_;
};

}  // namespace vc::a32x
