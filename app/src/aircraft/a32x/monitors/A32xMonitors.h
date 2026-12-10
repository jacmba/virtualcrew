#pragma once

#include <optional>

#include "domain/Sop.h"

namespace vc::a32x {

/**
 * Ten thousand feet, climb and descent: the pilot flying says "Ten thousand feet checks" and the pilot monitoring answers
 * "Ten thousand feet" (the lights and signs are the flows ClimbTenThousand and DescentTenThousand).
 */
class TenThousandMonitor final : public domain::CalloutMonitor {
public:
    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override;

private:
    /** Below 9500 ft once (a climb through 10000 ft is called) / above 10500 ft once (a descent is called) */
    bool belowSeen_ = false;
    bool aboveSeen_ = false;
};

/**
 * Landing: the deviation calls "Pitch, pitch" and "Bank, bank" below 100 ft, and on the rollout "Spoilers" / "No spoilers",
 * "Reverse green" / "No reverse", "Decel" / "No decel" and "Seventy knots". The calls of the aircraft (radio altitude,
 * "Minimum", "Retard") are never repeated.
 */
class LandingMonitor final : public domain::CalloutMonitor {
public:
    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override;

private:
    void deviations(const domain::SopContext& context, domain::CrewOutput& output);
    void rollout(const domain::SopContext& context, domain::CrewOutput& output);

    bool pitchCalled_ = false;
    bool bankCalled_ = false;

    std::optional<domain::TimeMs> touchdown_;
    bool spoilers_ = false;
    bool reverse_ = false;
    bool decel_ = false;
    bool seventyKnots_ = false;
    std::optional<domain::TimeMs> reverseSelected_;
    domain::TimeMs sampleAt_ = 0;
    double sampleSpeed_ = 0.0;
};

}  // namespace vc::a32x
