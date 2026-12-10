#include "application/probe/AircraftProbe.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace vc::app {

namespace {

const char* modeName(ProbeWriteMode mode) {
    switch (mode) {
        case ProbeWriteMode::Set: return "set";
        case ProbeWriteMode::Pulse: return "pulse";
        case ProbeWriteMode::Step: return "step";
    }
    return "?";
}

std::string trimmed(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(begin, end - begin);
}

}  // namespace

void AircraftProbe::log(const std::string& line) {
    const std::string text = "PROBE " + line;
    log_.info(text);
    probeLog_.write(text);
}

bool AircraftProbe::start(const std::vector<VariableSpec>& variables, const std::string& source) {
    if (active_) {
        stop();
    }
    if (variables.empty()) {
        return false;
    }
    variables_ = variables;
    changes_.clear();
    pending_.clear();
    missingReported_ = false;
    identityLogged_ = false;
    logPath_ = probeLog_.open();
    active_ = true;
    startedAt_ = clock_.nowMs();

    log("started: " + std::to_string(variables_.size()) + " variables from " + (source.empty() ? "?" : source) +
         (logPath_.empty() ? " (the dedicated log file could not be created)" : ", log file " + logPath_));
    if (simulator_.connectionState() != ConnectionState::Connected) {
        log("the simulator is not connected yet: the values arrive once it is");
    }
    logAircraft();
    probe_.probeSubscribe(variables_);
    return true;
}

void AircraftProbe::stop() {
    if (!active_) {
        return;
    }
    probe_.probeSubscribe({});
    log("stopped");
    probeLog_.close();
    active_ = false;
    pending_.clear();
}

void AircraftProbe::logAircraft() {
    identity_ = simulator_.aircraft();
    identityLogged_ = identity_.has_value();
    if (identity_) {
        log("aircraft title=\"" + identity_->title + "\" atcModel=\"" + identity_->atcModel + "\" atcType=\"" +
             identity_->atcType + "\"");
    } else {
        log("aircraft: none loaded (menus) or not identified yet");
    }
}

void AircraftProbe::tick() {
    if (!active_) {
        return;
    }
    const domain::TimeMs now = clock_.nowMs();

    // The aircraft may be identified after the start, or replaced
    if (const auto identity = simulator_.aircraft(); identity != identity_ && (identity || identityLogged_)) {
        logAircraft();
    }

    for (const auto& problem : probe_.takeProbeProblems()) {
        log("problem: " + problem);
    }

    const auto& values = probe_.probeValues();
    for (const auto& spec : variables_) {
        const auto observation = changes_.observe(spec.name, values.read(spec.name));
        switch (observation.kind) {
            case ProbeObservation::Kind::Initial:
                log("initial " + spec.name + " = " + formatProbeValue(observation.current));
                break;
            case ProbeObservation::Kind::Changed:
                log(spec.name + " " + formatProbeValue(observation.previous) + " -> " +
                     formatProbeValue(observation.current));
                break;
            case ProbeObservation::Kind::None:
                break;
        }
    }

    if (!missingReported_ && now - startedAt_ >= NO_VALUE_MS) {
        reportMissing();
    }
    runPending(now);
}

void AircraftProbe::reportMissing() {
    missingReported_ = true;
    if (simulator_.connectionState() != ConnectionState::Connected) {
        return;
    }
    std::vector<std::string> missing;
    for (const auto& spec : variables_) {
        if (!changes_.hasValue(spec.name)) {
            missing.push_back(spec.name);
        }
    }
    if (missing.empty()) {
        return;
    }
    std::string list;
    for (std::size_t i = 0; i < missing.size() && i < 30; ++i) {
        list += (i == 0 ? "" : ", ") + missing[i];
    }
    log("no value received for " + std::to_string(missing.size()) + " variables (rejected by the simulator or no flight loaded): " +
         list + (missing.size() > 30 ? ", ..." : ""));
}

void AircraftProbe::write(const std::string& name, double value, const std::string& note) {
    log("write " + name + " = " + formatProbeValue(value) + " (" + note + ")");
    simulator_.execute({domain::CockpitAction::setVariable(name, value)});
}

void AircraftProbe::runPending(domain::TimeMs now) {
    // Run the due items in order; a write may schedule the read back
    bool any = true;
    while (any) {
        any = false;
        for (std::size_t i = 0; i < pending_.size(); ++i) {
            if (pending_[i].due > now) {
                continue;
            }
            const Pending item = pending_[i];
            pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
            if (item.kind == Pending::Kind::Write) {
                write(item.name, item.value, item.note);
            } else {
                const double read = probe_.probeValues().read(item.name);
                log("readback " + item.name + " = " + formatProbeValue(read) + " (last value written: " +
                     formatProbeValue(item.value) + ")");
            }
            any = true;
            break;
        }
    }
}

std::string AircraftProbe::writeTest(const std::string& variable, double value, ProbeWriteMode mode) {
    if (!active_) {
        return "Start the probe first.";
    }
    std::string name = trimmed(variable);
    if (name.empty()) {
        return "Enter the variable name.";
    }
    if (!name.starts_with("L:") && !name.starts_with("A:")) {
        name = "L:" + name;
    }
    if (name.size() <= 2 || std::isnan(value) || std::isinf(value)) {
        return "Enter a valid variable name and value.";
    }
    if (simulator_.connectionState() != ConnectionState::Connected) {
        return "The simulator is not connected.";
    }

    // The read back needs the variable to be probed
    const bool probed = std::any_of(variables_.begin(), variables_.end(), [&](const auto& spec) { return spec.name == name; });
    if (!probed) {
        variables_.push_back({name, "number"});
        probe_.probeSubscribe(variables_);
    }

    const domain::TimeMs now = clock_.nowMs();
    double finalValue = value;
    switch (mode) {
        case ProbeWriteMode::Set:
            write(name, value, "set");
            break;
        case ProbeWriteMode::Pulse:
            write(name, 1.0, "pulse, press");
            pending_.push_back({now + PULSE_MS, Pending::Kind::Write, name, 0.0, "pulse, release"});
            finalValue = 0.0;
            break;
        case ProbeWriteMode::Step: {
            const double current = probe_.probeValues().read(name);
            if (std::isnan(current)) {
                return probed ? "The current value of " + name + " is not known (no data received)."
                              : name + " was just added to the probe: try again in a second.";
            }
            finalValue = current + value;
            write(name, finalValue, std::string("step from ") + formatProbeValue(current) + " by " + formatProbeValue(value));
            break;
        }
    }
    const domain::TimeMs readBackAt = now + (mode == ProbeWriteMode::Pulse ? PULSE_MS : 0) + READ_BACK_MS;
    pending_.push_back({readBackAt, Pending::Kind::ReadBack, name, finalValue, modeName(mode)});
    return {};
}

}  // namespace vc::app
