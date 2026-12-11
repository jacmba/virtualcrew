#include "DispatcherMonitor.h"

#include <cmath>

#include "application/crew/LoadSheetBuilder.h"
#include "domain/SessionVariables.h"

namespace vc::app::crew {

using domain::CrewOutput;
using domain::FlightPhase;
using domain::Utterance;

DispatcherMonitor::DispatcherMonitor(LoadSheetProfile profile) : profile_(std::move(profile)) {}

void DispatcherMonitor::reset() {
    arrived_ = false;
}

CrewOutput DispatcherMonitor::update(const domain::SopContext& context) {
    CrewOutput output;
    const auto& crew = context.crew;
    if (arrived_ || crew.phase() != FlightPhase::Preflight ||
        crew.preflightElapsedMs() < scaledPreflightTime(DISPATCHER_AT_MS, crew.preflightDurationMs())) {
        return output;
    }
    // an aircraft reader that does not know the setting (NaN): the dispatcher is there
    const double setting = context.aircraft.read(domain::session::DispatcherEnabled);
    if (!std::isnan(setting) && setting == 0.0) {
        return output;
    }
    arrived_ = true;
    output.say(Utterance::effect("doorKnock").withPause(DISPATCHER_KNOCK_PAUSE_MS));
    output.say(Utterance::dispatcher(std::string(domain::LOAD_SHEET_PHRASE)));
    output.say(Utterance::pf(std::string(domain::LOAD_SHEET_ACK_PHRASE)));
    output.loadSheet = buildLoadSheet(context.aircraft, profile_);
    return output;
}

}  // namespace vc::app::crew
