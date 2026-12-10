#pragma once

#include "application/AircraftModule.h"

namespace vc::a32x {

/** Fenix A320 family V3 (A319, A320, A321), Airbus SOP */
class A32xModule final : public app::AircraftModule {
public:
    [[nodiscard]] std::string id() const override { return "a32x"; }
    [[nodiscard]] std::string displayName() const override { return "Airbus A320 family (Fenix)"; }
    /**
     * The Fenix title contains "Fenix" and the variant ("FenixA320 CFM SL", "FenixA319 IAE SL"...). The ATC strings alone
     * are not enough: other A320 add-ons share them.
     */
    [[nodiscard]] bool matches(const app::AircraftIdentity& aircraft) const override;
    [[nodiscard]] std::vector<app::VariableSpec> variables() const override;
    [[nodiscard]] std::unique_ptr<domain::Sop> createSop() const override;
    [[nodiscard]] std::vector<app::AircraftOption> options() const override;
    [[nodiscard]] std::vector<app::TestAction> testActions() const override;
    [[nodiscard]] std::vector<app::BriefingField> briefingFields(domain::BriefingKind kind,
                                                                 const domain::VariableReader& aircraft) const override;
    [[nodiscard]] bool understandsSpokenBriefing() const override { return true; }
    [[nodiscard]] domain::BriefingValues parseSpokenBriefing(domain::BriefingKind kind, std::string_view transcript,
                                                             std::string_view language) const override;
};

}  // namespace vc::a32x
