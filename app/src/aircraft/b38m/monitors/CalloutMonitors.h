#pragma once

#include <array>
#include <optional>

#include "domain/Sop.h"

namespace vc::b38m {

/** Engine start: "Starter cutout" when the starter of an engine disengages */
class EngineStartMonitor final : public domain::CalloutMonitor {
public:
    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override { starterWasOn_ = {}; }

private:
    std::array<bool, 2> starterWasOn_{};
};

/** "One thousand to go" approaching the altitude selected on the MCP, in climb and descent */
class AltitudeMonitor final : public domain::CalloutMonitor {
public:
    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override { armed_ = false; }

private:
    bool armed_ = false;
};

/** Approach: "Localizer alive", "Glideslope alive", "One thousand" (radio altitude) */
class ApproachMonitor final : public domain::CalloutMonitor {
public:
    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override;

private:
    bool localizer_ = false;
    bool glideslope_ = false;
    bool oneThousand_ = false;
};

/** Landing rollout: "Speedbrakes up" / "Speedbrakes not up", "Reversers normal", "Sixty knots" */
class RolloutMonitor final : public domain::CalloutMonitor {
public:
    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override;

private:
    std::optional<domain::TimeMs> touchdown_;
    bool speedbrakes_ = false;
    bool reversers_ = false;
    bool sixtyKnots_ = false;
};

}  // namespace vc::b38m
