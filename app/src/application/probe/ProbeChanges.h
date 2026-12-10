#pragma once

#include <string>
#include <unordered_map>

namespace vc::app {

/** A value as written in the probe log: integers without decimals, others with up to 9 significant digits */
std::string formatProbeValue(double value);

/** What a new reading of a probed variable means */
struct ProbeObservation {
    enum class Kind {
        /** Nothing to report: not a number yet, or the same value as before */
        None,
        /** First value received */
        Initial,
        /** Different from the previous value */
        Changed,
    };
    Kind kind = Kind::None;
    double previous = 0.0;
    double current = 0.0;
};

/** Remembers the last value of each variable and tells which readings are worth logging */
class ProbeChangeDetector {
public:
    ProbeObservation observe(const std::string& name, double value);

    [[nodiscard]] bool hasValue(const std::string& name) const { return last_.contains(name); }

    void clear() { last_.clear(); }

private:
    std::unordered_map<std::string, double> last_;
};

}  // namespace vc::app
