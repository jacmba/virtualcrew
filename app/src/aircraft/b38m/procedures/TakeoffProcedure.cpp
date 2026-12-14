#include "TakeoffProcedure.h"

#include <cmath>
#include <map>

#include "aircraft/b38m/B38mControls.h"
#include "aircraft/b38m/B38mVariables.h"

namespace vc::b38m {

using domain::CalloutStep;
using domain::Gestures;
using domain::OrderStep;
using domain::PhraseId;
using domain::VariableReader;

namespace {

constexpr double TAKEOFF_ROLL_SPEED = 40.0;
constexpr double EIGHTY_KNOTS = 80.0;
/** "Thrust set" is announced before this speed */
constexpr double THRUST_SET_LATEST_SPEED = 80.0;
/** Lever position (percent) from which "thrust set" is called at 40 kt: derated and autothrottle takeoffs stay low */
constexpr double THRUST_SET_LEVER = 60.0;
/** "Thrust set" is called at this speed whatever the levers show */
constexpr double THRUST_SET_ANY_LEVER_SPEED = 60.0;
/** VR - V1 up to this gap, or an unknown VR: one combined "V1, rotate" call, in knots */
constexpr double COMBINED_V1_ROTATE_GAP = 3.0;
/** Radio altitude above which the climb is considered established, in feet */
constexpr double POSITIVE_RATE_RADIO_ALTITUDE = 20.0;
/** Acceleration height: flaps retraction above it, in feet */
constexpr double ACCELERATION_HEIGHT = 1000.0;
/** Margin above V1 to skip the call when the moment has passed, in knots */
constexpr double LATE_CALLOUT_MARGIN = 15.0;
/** Ground speed below which the aircraft taxies again, in knots */
constexpr double TAXI_SPEED = 30.0;
/** Placard speeds of the flaps positions, in knots */
constexpr double FLAPS_1_5_PLACARD = 250.0;
constexpr double FLAPS_15_PLACARD = 200.0;
constexpr double FLAPS_30_PLACARD = 175.0;
constexpr double FLAPS_40_PLACARD = 162.0;
/** Placard speed of the landing gear extension, in knots */
constexpr double GEAR_PLACARD = 270.0;
/** "Gear down, flaps 15": the flaps are set this long after the gear lever, the speedbrake armed after the flaps */
constexpr int FLAPS_AFTER_GEAR_MS = 1500;
constexpr int SPEEDBRAKE_AFTER_FLAPS_MS = 1000;
/** Lanes of the orders of the approach: the flaps in sequence, the gear down at any time (voice recognition) */
const std::string FLAPS_LANE = "flaps";
const std::string GEAR_LANE = "gear";

using state::airborne;
using state::flapsIndex;
using state::ias;

bool climbing(const VariableReader& aircraft) {
    return airborne(aircraft) && aircraft.read(var::VerticalSpeed) > 0.0 &&
           aircraft.read(var::RadioAltitude) > POSITIVE_RATE_RADIO_ALTITUDE;
}

bool aboveAccelerationHeight(const VariableReader& aircraft) {
    return airborne(aircraft) && aircraft.read(var::RadioAltitude) > ACCELERATION_HEIGHT;
}

/** One call "V1, rotate" when VR is unknown or at most 3 kt above V1 (V1 itself must be known) */
bool combinedV1Rotate(const VariableReader& aircraft) {
    const auto v1 = state::v1(aircraft);
    const auto vr = state::vr(aircraft);
    return v1 && (!vr || *vr - *v1 <= COMBINED_V1_ROTATE_GAP);
}

bool tooLateForV1(const VariableReader& aircraft) {
    return ias(aircraft) > state::v1(aircraft).value_or(0.0) + LATE_CALLOUT_MARGIN;
}

std::function<std::optional<PhraseId>(const VariableReader&)> confirm(PhraseId phrase) {
    return [phrase = std::move(phrase)](const VariableReader&) { return std::optional<PhraseId>(phrase); };
}

std::function<Gestures(const VariableReader&)> setFlaps(int index) {
    return [index](const VariableReader&) { return controls::flaps(index); };
}

/** Flaps retraction order to a position: done once the flaps are at or above it */
OrderStep retractFlaps(const std::string& id, const PhraseId& phrase, int index) {
    return OrderStep{
        id,     aboveAccelerationHeight, [index](const VariableReader& a) { return flapsIndex(a) <= index; },
        phrase, confirm(phrase),         std::nullopt,
        setFlaps(index),
    };
}

/** Flaps extension order: available below the placard speed, done once the flaps are at or beyond the position */
OrderStep extendFlaps(const std::string& id, const PhraseId& phrase, int index, double placard) {
    OrderStep step{
        id,
        [placard](const VariableReader& a) { return ias(a) <= placard; },
        [index](const VariableReader& a) { return flapsIndex(a) >= index; },
        phrase,
        confirm(phrase),
        PhraseId("checkSpeed"),
        setFlaps(index),
    };
    // the flaps stay in sequence, the gear down may come before them (voice recognition)
    step.lane = FLAPS_LANE;
    return step;
}

/** The speedbrake armed one second after the previous gesture, if it is not armed already */
void armSpeedbrake(const VariableReader& aircraft, Gestures& gestures) {
    if (aircraft.isOn(var::SpeedbrakeArmed)) {
        return;
    }
    auto speedbrake = controls::speedbrakeArm(true);
    if (!gestures.empty()) {
        speedbrake.front().pauseBeforeMs = SPEEDBRAKE_AFTER_FLAPS_MS;
    }
    gestures.insert(gestures.end(), speedbrake.begin(), speedbrake.end());
}

OrderStep gearUpOrder() {
    return OrderStep{
        "gearUp",           airborne, [](const VariableReader& a) { return !state::gearDown(a); },
        "gearUp",           confirm("gearUp"), std::nullopt,
        [](const VariableReader&) { return controls::gearUp(); },
    };
}

CalloutStep positiveRate() {
    return CalloutStep{"positiveRate", climbing, {}, "positiveRate", std::nullopt};
}

}  // namespace

domain::Procedure takeoffProcedure() {
    domain::Procedure procedure;
    procedure.id = TAKEOFF_PROCEDURE_ID;

    procedure.steps.emplace_back(OrderStep{
        "announceTakeoff",
        state::onGround,
        // the takeoff was started without the announcement, the crew goes on with the callouts
        [](const VariableReader& a) { return ias(a) >= TAKEOFF_ROLL_SPEED; },
        "takeoff",
        confirm("check"),
        std::nullopt,
        // the pilot monitoring switches the landing lights on after the announcement (not in the line-up flow: the
        // lights must not be on before "Takeoff"), if they are not on already
        [](const VariableReader& a) {
            return state::landingLightsOn(a) ? Gestures{} : controls::landingLights(true);
        },
    });
    procedure.steps.emplace_back(CalloutStep{
        "thrustSet",
        [](const VariableReader& a) {
            return (state::thrustLeversAbove(a, THRUST_SET_LEVER) && ias(a) >= TAKEOFF_ROLL_SPEED) ||
                   ias(a) >= THRUST_SET_ANY_LEVER_SPEED;
        },
        [](const VariableReader& a) { return ias(a) >= THRUST_SET_LATEST_SPEED || airborne(a); },
        "thrustSet",
        std::nullopt,
    });
    procedure.steps.emplace_back(CalloutStep{
        "eightyKnots",
        [](const VariableReader& a) { return ias(a) >= EIGHTY_KNOTS; },
        [](const VariableReader& a) { return airborne(a); },
        "eightyKnots",
        PhraseId("check"),
    });
    procedure.steps.emplace_back(CalloutStep{
        "v1",
        [](const VariableReader& a) { return ias(a) >= state::v1(a).value_or(0.0); },
        [](const VariableReader& a) { return !state::v1(a) || combinedV1Rotate(a) || tooLateForV1(a); },
        "v1",
        std::nullopt,
    });
    procedure.steps.emplace_back(CalloutStep{
        "v1Rotate",
        [](const VariableReader& a) { return ias(a) >= state::v1(a).value_or(0.0); },
        [](const VariableReader& a) { return !combinedV1Rotate(a) || tooLateForV1(a); },
        "v1Rotate",
        std::nullopt,
    });
    procedure.steps.emplace_back(CalloutStep{
        "rotate",
        [](const VariableReader& a) { return ias(a) >= state::vr(a).value_or(0.0); },
        [](const VariableReader& a) { return !state::vr(a) || combinedV1Rotate(a) || airborne(a); },
        "rotate",
        std::nullopt,
    });
    procedure.steps.emplace_back(positiveRate());
    procedure.steps.emplace_back(gearUpOrder());
    procedure.steps.emplace_back(retractFlaps("flapsFive", "flapsFive", flaps::Five));
    procedure.steps.emplace_back(retractFlaps("flapsOne", "flapsOne", flaps::One));
    procedure.steps.emplace_back(retractFlaps("flapsUp", "flapsUp", flaps::Up));

    procedure.abort = domain::Procedure::Abort{
        [](const VariableReader& a, std::size_t) {
            const auto v1 = state::v1(a);
            return state::onGround(a) && (!v1 || ias(a) < *v1);
        },
        "reject",
        {},
    };
    procedure.notApplicable = airborne;
    // started again by the SOP after a rejected takeoff, back to the taxi
    procedure.reset = [](const VariableReader&) { return false; };
    return procedure;
}

domain::Procedure approachProcedure() {
    domain::Procedure procedure;
    procedure.id = APPROACH_PROCEDURE_ID;

    procedure.steps.emplace_back(extendFlaps("flapsOne", "flapsOne", flaps::One, FLAPS_1_5_PLACARD));
    procedure.steps.emplace_back(extendFlaps("flapsFive", "flapsFive", flaps::Five, FLAPS_1_5_PLACARD));
    {
        // "Gear down, flaps fifteen"; "flaps fifteen" once the gear was lowered earlier (voice recognition)
        const auto phraseFor = [](const VariableReader& a) {
            return PhraseId(state::gearDown(a) ? "flapsFifteen" : "gearDownFlapsFifteen");
        };
        OrderStep step{
            "gearDownFlapsFifteen",
            [](const VariableReader& a) { return ias(a) <= std::min(GEAR_PLACARD, FLAPS_15_PLACARD); },
            [](const VariableReader& a) { return state::gearDown(a) && flapsIndex(a) >= flaps::Fifteen; },
            "gearDownFlapsFifteen",
            [phraseFor](const VariableReader& a) { return std::optional<PhraseId>(phraseFor(a)); },
            PhraseId("checkSpeed"),
            [](const VariableReader& a) {
                // gear first, then the flaps, the speedbrake last: one gesture after the other
                Gestures gestures;
                if (!state::gearDown(a)) {
                    gestures = controls::gearDown();
                }
                if (flapsIndex(a) < flaps::Fifteen) {
                    auto flaps = controls::flaps(flaps::Fifteen);
                    if (!gestures.empty()) {
                        flaps.front().pauseBeforeMs = FLAPS_AFTER_GEAR_MS;
                    }
                    gestures.insert(gestures.end(), flaps.begin(), flaps.end());
                }
                armSpeedbrake(a, gestures);
                return gestures;
            },
        };
        step.orderFor = phraseFor;
        step.lane = FLAPS_LANE;
        procedure.steps.emplace_back(std::move(step));
    }
    {
        // the gear down alone, whenever the pilot flying wants it (energy management): the speedbrake is armed with it
        OrderStep gear{
            "gearDown",
            [](const VariableReader& a) { return airborne(a) && ias(a) <= GEAR_PLACARD; },
            [](const VariableReader& a) { return state::gearDown(a); },
            "gearDown",
            confirm("gearDown"),
            PhraseId("checkSpeed"),
            [](const VariableReader& a) {
                Gestures gestures = controls::gearDown();
                armSpeedbrake(a, gestures);
                return gestures;
            },
        };
        gear.lane = GEAR_LANE;
        procedure.extraOrders.push_back(std::move(gear));
    }
    // the landing flaps as briefed: 30 (default) or 40
    auto flapsThirty = extendFlaps("flapsThirty", "flapsThirty", flaps::Thirty, FLAPS_30_PLACARD);
    flapsThirty.done = [](const VariableReader& a) {
        return flapsIndex(a) >= flaps::Thirty || state::briefedLandingFlaps(a) != flaps::Thirty;
    };
    procedure.steps.emplace_back(std::move(flapsThirty));
    auto flapsForty = extendFlaps("flapsForty", "flapsForty", flaps::Forty, FLAPS_40_PLACARD);
    flapsForty.done = [](const VariableReader& a) {
        return flapsIndex(a) >= flaps::Forty || state::briefedLandingFlaps(a) != flaps::Forty;
    };
    procedure.steps.emplace_back(std::move(flapsForty));

    // started again for each approach by the SOP
    procedure.reset = [](const VariableReader&) { return false; };
    return procedure;
}

domain::Procedure goAroundProcedure() {
    domain::Procedure procedure;
    procedure.id = GO_AROUND_PROCEDURE_ID;

    procedure.steps.emplace_back(OrderStep{
        "goAroundFlapsFifteen",
        airborne,
        [](const VariableReader& a) { return flapsIndex(a) <= flaps::Fifteen; },
        "goAroundFlapsFifteen",
        confirm("flapsFifteen"),
        std::nullopt,
        setFlaps(flaps::Fifteen),
    });
    procedure.steps.emplace_back(positiveRate());
    procedure.steps.emplace_back(gearUpOrder());
    procedure.steps.emplace_back(retractFlaps("flapsFive", "flapsFive", flaps::Five));
    procedure.steps.emplace_back(retractFlaps("flapsOne", "flapsOne", flaps::One));
    procedure.steps.emplace_back(retractFlaps("flapsUp", "flapsUp", flaps::Up));

    procedure.reset = [](const VariableReader&) { return false; };
    return procedure;
}

std::string orderLabel(const std::string& orderId) {
    static const std::map<std::string, std::string> labels = {
        {"startFirstTwo", "Start engine 2"},
        {"startSecondTwo", "Start engine 2"},
        {"startFirstOne", "Start engine 1"},
        {"startSecondOne", "Start engine 1"},
        {"announceTakeoff", "Takeoff"},
        {"gearUp", "Gear up"},
        {"flapsFive", "Flaps 5"},
        {"flapsOne", "Flaps 1"},
        {"flapsUp", "Flaps up"},
        {"gearDownFlapsFifteen", "Gear down, flaps 15"},
        {"gearDown", "Gear down"},
        {"flapsThirty", "Flaps 30"},
        {"flapsForty", "Flaps 40"},
        {"goAroundFlapsFifteen", "Go-around, flaps 15"},
    };
    const auto it = labels.find(orderId);
    return it != labels.end() ? it->second : orderId;
}

}  // namespace vc::b38m
