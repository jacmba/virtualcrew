#include "EngineStartProcedure.h"

#include "aircraft/b38m/B38mControls.h"
#include "aircraft/b38m/B38mVariables.h"

namespace vc::b38m {

using domain::Gestures;
using domain::OrderStep;
using domain::PhraseId;
using domain::VariableReader;

namespace {

/** Pause between the pack switches and the start switch, in milliseconds */
constexpr int PACKS_TO_START_SWITCH_MS = 900;

bool anyEngineStarted(const VariableReader& a) {
    return state::engineStarted(a, 1) || state::engineStarted(a, 2);
}

/**
 * The order to start `engine`. `first`: the first engine of the start, the packs go OFF (unless confirmed OFF) before the
 * start switch goes to GND. `done`: the order is not needed anymore.
 */
OrderStep startOrder(const std::string& id, const PhraseId& phrase, int engine, bool first, domain::Condition done) {
    OrderStep step;
    step.id = id;
    step.done = std::move(done);
    step.order = phrase;
    step.confirmation = [](const VariableReader&) { return std::optional<PhraseId>("check"); };
    if (first) {
        // the start order is always possible: the SOP offers it once the before start checklist and flow are done
        step.available = {};
    } else {
        // the other engine is started once the first one is stable (running, starter cut out)
        const int other = engine == 1 ? 2 : 1;
        step.available = [other](const VariableReader& a) { return state::engineStable(a, other); };
    }
    step.actions = [engine, first](const VariableReader& a) {
        Gestures gestures;
        if (first && !state::packsAt(a, pack::Off)) {
            gestures = controls::packs(pack::Off);
        }
        auto start = controls::engineStartSwitch(engine, ignition::Ground);
        if (!gestures.empty()) {
            start.front().pauseBeforeMs = PACKS_TO_START_SWITCH_MS;
        }
        gestures.insert(gestures.end(), start.begin(), start.end());
        return gestures;
    };
    return step;
}

}  // namespace

domain::Procedure engineStartProcedure() {
    domain::Procedure procedure;
    procedure.id = ENGINE_START_PROCEDURE_ID;

    const auto twoThenOne = [](const VariableReader& a) {
        return state::briefedStartSequence(a) == startSequence::TwoThenOne;
    };
    const auto oneThenTwo = [](const VariableReader& a) {
        return state::briefedStartSequence(a) == startSequence::OneThenTwo;
    };

    // briefed "2 then 1": engine 2 first. Not needed when the other sequence is briefed or any engine was started
    procedure.steps.emplace_back(startOrder(
        "startFirstTwo", "startEngineTwo", 2, true,
        [twoThenOne](const VariableReader& a) { return !twoThenOne(a) || anyEngineStarted(a); }));
    // engine 1 as the second engine: done when started; skipped when it is the first one (nothing else started yet)
    procedure.steps.emplace_back(startOrder(
        "startSecondOne", "startEngineOne", 1, false, [twoThenOne](const VariableReader& a) {
            return state::engineStarted(a, 1) || (!twoThenOne(a) && !state::engineStarted(a, 2));
        }));
    // briefed "1 then 2"
    procedure.steps.emplace_back(startOrder(
        "startFirstOne", "startEngineOne", 1, true,
        [oneThenTwo](const VariableReader& a) { return !oneThenTwo(a) || anyEngineStarted(a); }));
    procedure.steps.emplace_back(startOrder(
        "startSecondTwo", "startEngineTwo", 2, false, [oneThenTwo](const VariableReader& a) {
            return state::engineStarted(a, 2) || (!oneThenTwo(a) && !state::engineStarted(a, 1));
        }));

    // nothing to start with both engines running
    procedure.notApplicable = state::bothEnginesRunning;
    // reset by the SOP when the phase is forced back
    procedure.reset = [](const VariableReader&) { return false; };
    return procedure;
}

}  // namespace vc::b38m
