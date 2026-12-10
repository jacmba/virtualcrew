#include "application/probe/ProbeChanges.h"

#include <cmath>
#include <cstdio>

namespace vc::app {

std::string formatProbeValue(double value) {
    if (std::isnan(value)) {
        return "NaN";
    }
    if (std::isinf(value)) {
        return value > 0 ? "inf" : "-inf";
    }
    if (value == 0.0) {
        return "0";
    }
    char buffer[64];
    if (value == std::trunc(value) && std::fabs(value) < 1e15) {
        std::snprintf(buffer, sizeof(buffer), "%.0f", value);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.9g", value);
    }
    return buffer;
}

ProbeObservation ProbeChangeDetector::observe(const std::string& name, double value) {
    ProbeObservation observation;
    if (std::isnan(value)) {
        return observation;
    }
    const auto it = last_.find(name);
    if (it == last_.end()) {
        last_.emplace(name, value);
        observation.kind = ProbeObservation::Kind::Initial;
        observation.current = value;
        return observation;
    }
    if (it->second != value) {
        observation.kind = ProbeObservation::Kind::Changed;
        observation.previous = it->second;
        observation.current = value;
        it->second = value;
    }
    return observation;
}

}  // namespace vc::app
