#include "A32xProcedures.h"

#include <algorithm>
#include <map>

#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xVariables.h"

namespace vc::a32x {

using domain::CalloutStep;
using domain::Gestures;
using domain::OrderStep;
using domain::PhraseId;
using domain::VariableReader;

namespace {

constexpr double TAKEOFF_ROLL_SPEED = 40.0;
/** "Thrust set" is called before this speed, in knots */
constexpr double THRUST_SET_LATEST_SPEED = 80.0;
constexpr double ONE_HUNDRED_KNOTS = 100.0;
/** VR - V1 up to this gap: one combined "V1, rotate" call, in knots */
constexpr double COMBINED_V1_ROTATE_GAP = 3.0;
/** Margin above V1 after which the call is skipped, in knots */
constexpr double LATE_CALLOUT_MARGIN = 15.0;
/** Radio altitude above which the climb is positive, in feet */
constexpr double POSITIVE_CLIMB_RADIO_ALTITUDE = 15.0;
/** The flaps are retracted above this radio altitude, in feet (the F and S speeds are not readable) */
constexpr double FLAPS_RETRACTION_HEIGHT = 400.0;
/** Flaps and gear speeds (A320 family, VFE and VLO) in knots, from the research */
constexpr double VFE_CONF_1 = 230.0;
constexpr double VFE_CONF_2 = 200.0;
constexpr double VFE_CONF_3 = 185.0;
constexpr double VFE_FULL = 177.0;
constexpr double GEAR_EXTENSION_SPEED = 250.0;
/** Lanes of the orders of the approach: the flaps in sequence, the gear down at any time (voice recognition) */
const std::string FLAPS_LANE = "flaps";
const std::string GEAR_LANE = "gear";

using state::airborne;
using state::flapsPosition;
using state::ias;

bool climbing(const VariableReader& aircraft) {
    return airborne(aircraft) && state::value(aircraft, var::VerticalSpeed) > 0.0 &&
           state::value(aircraft, var::RadioAltitude) > POSITIVE_CLIMB_RADIO_ALTITUDE;
}

bool landingLightsOn(const VariableReader& aircraft) {
    return state::value(aircraft, var::LandingLeft) == position::LandingOn &&
           state::value(aircraft, var::LandingRight) == position::LandingOn;
}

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

/**
 * The pilot flying announces the FMA after setting the thrust levers (MAN FLEX or MAN TOGA, by the detent): "thrust set"
 * of the pilot monitoring only comes after it. Not needed once the speed is past the "thrust set" limit.
 */
OrderStep fmaCall(const std::string& id, const PhraseId& phrase, bool toga) {
    OrderStep step;
    step.id = id;
    step.available = [toga](const VariableReader& a) {
        return state::onGround(a) && state::takeoffThrust(a) && state::takeoffThrustToga(a) == toga;
    };
    step.done = [toga](const VariableReader& a) {
        return ias(a) >= THRUST_SET_LATEST_SPEED || airborne(a) || state::takeoffThrustToga(a) != toga;
    };
    step.order = phrase;
    // the pilot monitoring answers with "thrust set", a callout of the procedure
    step.confirmation = [](const VariableReader&) { return std::optional<PhraseId>(); };
    return step;
}

CalloutStep positiveClimb() {
    return CalloutStep{"positiveClimb", climbing, {}, "positiveClimb", std::nullopt};
}

OrderStep gearUpOrder() {
    return OrderStep{
        "gearUp",
        airborne,
        [](const VariableReader& a) { return !state::gearDown(a); },
        "gearUp",
        confirm("gearUp"),
        std::nullopt,
        [](const VariableReader&) { return controls::gearUp(); },
    };
}

/** Flaps retraction order to a lever position: done once the lever is at or below it */
OrderStep retractFlaps(const std::string& id, const PhraseId& phrase, int position) {
    OrderStep step;
    step.id = id;
    step.available = [](const VariableReader& a) {
        return airborne(a) && state::value(a, var::RadioAltitude) > FLAPS_RETRACTION_HEIGHT;
    };
    step.done = [position](const VariableReader& a) { return flapsPosition(a) <= position; };
    step.order = phrase;
    step.confirmation = confirm(phrase);
    step.confirmationPrefix = PhraseId("speedCheck");
    // with the flaps at zero the Flaps zero flow disarms the ground spoilers and puts the nose and turnoff lights out
    step.actions = [position](const VariableReader&) { return controls::flaps(position); };
    return step;
}

/** Flaps extension order: available below the VFE of the position, done once the lever is at or beyond it */
OrderStep extendFlaps(const std::string& id, const PhraseId& phrase, int position, double vfe) {
    OrderStep step;
    step.id = id;
    step.available = [vfe](const VariableReader& a) { return ias(a) <= vfe; };
    step.done = [position](const VariableReader& a) { return flapsPosition(a) >= position; };
    step.order = phrase;
    step.confirmation = confirm(phrase);
    step.confirmationPrefix = PhraseId("speedCheck");
    step.unavailablePhrase = PhraseId("checkSpeed");
    step.actions = [position](const VariableReader&) { return controls::flaps(position); };
    // the flaps stay in sequence, the gear down may come before them (voice recognition)
    step.lane = FLAPS_LANE;
    return step;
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
        // the first officer acknowledges the announcement (as in the 737)
        confirm("check"),
        std::nullopt,
        // the pilot monitoring switches the landing lights on after the announcement (not in the line-up flow: the lights
        // must not be on before "Takeoff"), if they are not on already; the nose light is set by the line-up flow
        [](const VariableReader& a) {
            return landingLightsOn(a) ? Gestures{} : controls::landingLights(true);
        },
    });
    procedure.steps.emplace_back(fmaCall("fmaFlex", "fmaManFlexSrsRunway", false));
    procedure.steps.emplace_back(fmaCall("fmaToga", "fmaManTogaSrsRunway", true));
    procedure.steps.emplace_back(CalloutStep{
        "thrustSet",
        [](const VariableReader& a) { return state::takeoffThrust(a) && ias(a) >= TAKEOFF_ROLL_SPEED; },
        [](const VariableReader& a) { return ias(a) >= THRUST_SET_LATEST_SPEED || airborne(a); },
        "thrustSet",
        std::nullopt,
    });
    procedure.steps.emplace_back(CalloutStep{
        "oneHundredKnots",
        [](const VariableReader& a) { return ias(a) >= ONE_HUNDRED_KNOTS; },
        [](const VariableReader& a) { return airborne(a); },
        "oneHundredKnots",
        std::nullopt,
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
    procedure.steps.emplace_back(positiveClimb());
    procedure.steps.emplace_back(gearUpOrder());
    procedure.steps.emplace_back(retractFlaps("flapsTwo", "flapsTwo", flaps::Two));
    procedure.steps.emplace_back(retractFlaps("flapsOne", "flapsOne", flaps::One));
    procedure.steps.emplace_back(retractFlaps("flapsZero", "flapsZero", flaps::Up));

    procedure.abort = domain::Procedure::Abort{
        [](const VariableReader& a, std::size_t) {
            const auto v1 = state::v1(a);
            return state::onGround(a) && (!v1 || ias(a) < *v1);
        },
        "stop",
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

    procedure.steps.emplace_back(extendFlaps("flapsOne", "flapsOne", flaps::One, VFE_CONF_1));
    procedure.steps.emplace_back(extendFlaps("flapsTwo", "flapsTwo", flaps::Two, VFE_CONF_2));
    {
        OrderStep gear;
        gear.id = "gearDown";
        gear.available = [](const VariableReader& a) { return ias(a) <= GEAR_EXTENSION_SPEED; };
        gear.done = [](const VariableReader& a) { return state::gearDown(a); };
        gear.order = "gearDown";
        gear.confirmation = confirm("gearDown");
        gear.unavailablePhrase = PhraseId("checkSpeed");
        gear.actions = [](const VariableReader&) { return controls::gearDown(); };
        gear.lane = GEAR_LANE;
        procedure.steps.emplace_back(std::move(gear));
    }
    procedure.steps.emplace_back(extendFlaps("flapsThree", "flapsThree", flaps::Three, VFE_CONF_3));
    // CONF FULL unless CONF 3 is briefed
    auto flapsFull = extendFlaps("flapsFull", "flapsFull", flaps::Full, VFE_FULL);
    flapsFull.done = [](const VariableReader& a) {
        return flapsPosition(a) >= flaps::Full || state::briefedLandingConf(a) != flaps::Full;
    };
    procedure.steps.emplace_back(std::move(flapsFull));

    // started again for each approach by the SOP
    procedure.reset = [](const VariableReader&) { return false; };
    return procedure;
}

domain::Procedure goAroundProcedure() {
    domain::Procedure procedure;
    procedure.id = GO_AROUND_PROCEDURE_ID;

    {
        // one step up: FULL to 3, 3 to 2, 2 to 1 (never to CONF 0 or past the CONF 1 of the takeoff)
        OrderStep step;
        step.id = "goAroundFlaps";
        step.available = airborne;
        step.done = [](const VariableReader& a) { return flapsPosition(a) <= flaps::One; };
        step.order = "goAroundFlaps";
        step.confirmation = [](const VariableReader& a) {
            switch (flapsPosition(a)) {
                case flaps::Full: return std::optional<PhraseId>("flapsThree");
                case flaps::Three: return std::optional<PhraseId>("flapsTwo");
                default: return std::optional<PhraseId>("flapsOne");
            }
        };
        step.confirmationPrefix = PhraseId("speedCheck");
        step.actions = [](const VariableReader& a) {
            return controls::flaps(std::max(flapsPosition(a) - 1, static_cast<int>(flaps::One)));
        };
        procedure.steps.emplace_back(std::move(step));
    }
    procedure.steps.emplace_back(positiveClimb());
    procedure.steps.emplace_back(gearUpOrder());
    // no stop at flaps 2: the F speed order goes to flaps 1
    procedure.steps.emplace_back(retractFlaps("flapsOne", "flapsOne", flaps::One));
    procedure.steps.emplace_back(retractFlaps("flapsZero", "flapsZero", flaps::Up));

    procedure.reset = [](const VariableReader&) { return false; };
    return procedure;
}

std::string orderLabel(const std::string& orderId) {
    static const std::map<std::string, std::string> labels = {
        {"announceTakeoff", "Takeoff"},
        {"fmaFlex", "FMA call (MAN FLEX)"},
        {"fmaToga", "FMA call (MAN TOGA)"},
        {"gearUp", "Gear up"},
        {"flapsOne", "Flaps 1"},
        {"flapsTwo", "Flaps 2"},
        {"flapsThree", "Flaps 3"},
        {"flapsFull", "Full flaps"},
        {"flapsZero", "Flaps 0"},
        {"gearDown", "Gear down"},
        {"goAroundFlaps", "Go around, flaps"},
    };
    const auto it = labels.find(orderId);
    return it != labels.end() ? it->second : orderId;
}

}  // namespace vc::a32x
