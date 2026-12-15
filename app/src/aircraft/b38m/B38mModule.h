#pragma once

#include "application/AircraftModule.h"

namespace vc::b38m {

/** Asobo Boeing 737 MAX 8, Boeing 737 MAX SOP */
class B38mModule final : public app::AircraftModule {
public:
    [[nodiscard]] std::string id() const override { return "b38m"; }
    [[nodiscard]] std::string displayName() const override { return "Boeing 737 MAX 8 (Asobo)"; }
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
};

}  // namespace vc::b38m
