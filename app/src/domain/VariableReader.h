#pragma once

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace vc::domain {

/**
 * The aircraft as perceived by the crew: reads a variable by name, e.g. "A:INDICATED ALTITUDE, feet",
 * "L:SOME_LOCAL_VAR" or "B:SOME_INPUT_EVENT". Aircraft modules may define their own computed names (prefix "VC:").
 * Returns NaN for an unknown variable.
 */
class VariableReader {
public:
    virtual ~VariableReader() = default;

    [[nodiscard]] virtual double read(std::string_view name) const = 0;

    /** A text variable (e.g. "A:ATC ID"), nullopt if unknown or empty. Readers without text variables answer nothing. */
    [[nodiscard]] virtual std::optional<std::string> text(std::string_view name) const {
        (void)name;
        return std::nullopt;
    }

    /** True if the variable is 1 (switches, booleans) */
    [[nodiscard]] bool isOn(std::string_view name) const { return read(name) == 1.0; }

    /** True if the variable is known and not 0 */
    [[nodiscard]] bool isSet(std::string_view name) const {
        const double value = read(name);
        return !std::isnan(value) && value != 0.0;
    }
};

/** Values of the variables at one point in time */
class VariableSnapshot final : public VariableReader {
public:
    [[nodiscard]] double read(std::string_view name) const override {
        const auto it = values_.find(std::string(name));
        return it == values_.end() ? std::numeric_limits<double>::quiet_NaN() : it->second;
    }

    [[nodiscard]] std::optional<std::string> text(std::string_view name) const override {
        const auto it = texts_.find(std::string(name));
        if (it == texts_.end() || it->second.empty()) {
            return std::nullopt;
        }
        return it->second;
    }

    void set(std::string_view name, double value) { values_[std::string(name)] = value; }
    void setText(std::string_view name, std::string value) { texts_[std::string(name)] = std::move(value); }

    [[nodiscard]] const std::unordered_map<std::string, double>& values() const { return values_; }

private:
    std::unordered_map<std::string, double> values_;
    std::unordered_map<std::string, std::string> texts_;
};

/** A reader which answers some names itself and delegates the others, e.g. to expose the state of the crew */
template <typename Override>
class OverlayReader final : public VariableReader {
public:
    OverlayReader(const VariableReader& base, Override override) : base_(base), override_(std::move(override)) {}

    [[nodiscard]] double read(std::string_view name) const override {
        double value = 0.0;
        if (override_(name, value)) {
            return value;
        }
        return base_.read(name);
    }

    [[nodiscard]] std::optional<std::string> text(std::string_view name) const override { return base_.text(name); }

private:
    const VariableReader& base_;
    Override override_;
};

}  // namespace vc::domain
