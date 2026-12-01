#include "FlightScenario.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "SimulatedAircraft.h"

namespace vc::testbench {

namespace {

constexpr const char* ON_GROUND = "A:SIM ON GROUND";
constexpr const char* IAS = "A:AIRSPEED INDICATED";
constexpr const char* GROUND_SPEED = "A:GROUND VELOCITY";
constexpr const char* VERTICAL_SPEED = "A:VERTICAL SPEED";
constexpr const char* RADIO_ALTITUDE = "A:PLANE ALT ABOVE GROUND MINUS CG";
constexpr const char* INDICATED_ALTITUDE = "A:INDICATED ALTITUDE";
constexpr const char* PARKING_BRAKE = "A:BRAKE PARKING POSITION";
constexpr const char* THROTTLE_1 = "A:GENERAL ENG THROTTLE LEVER POSITION:1";
constexpr const char* THROTTLE_2 = "A:GENERAL ENG THROTTLE LEVER POSITION:2";
constexpr const char* COMBUSTION_1 = "A:GENERAL ENG COMBUSTION:1";
constexpr const char* COMBUSTION_2 = "A:GENERAL ENG COMBUSTION:2";
constexpr const char* V1_VAR = "L:AIRLINER_V1_SPEED";
constexpr const char* VR_VAR = "L:AIRLINER_VR_SPEED";
constexpr const char* V2_VAR = "L:AIRLINER_V2_SPEED";

constexpr double LIFTOFF_MARGIN = 5.0;  // knots above VR
constexpr double INITIAL_CLIMB_RATE = 2000.0;
constexpr double TAKEOFF_ROTATION_RATE = 1500.0;
constexpr double DESCENT_RATE = -3000.0;
constexpr double FLARE_RATE = -700.0;
constexpr double ROLLOUT_DECELERATION = 4.0;  // knots per second
constexpr double APPROACH_SPEED = 140.0;
constexpr double DESCENT_START_SPEED = 250.0;
constexpr double FINAL_SPEED = 135.0;

/** Moves value toward target by at most maxStep */
double approach(double value, double target, double maxStep) {
    return value < target ? std::min(value + maxStep, target) : std::max(value - maxStep, target);
}

}  // namespace

FlightScenario::FlightScenario(SimulatedAircraft& aircraft, QObject* parent) : QObject(parent), aircraft_(aircraft) {}

QString FlightScenario::stepName(Step step) {
    switch (step) {
        case Step::Parked: return QStringLiteral("Parked");
        case Step::Taxi: return QStringLiteral("Taxi");
        case Step::TakeoffRoll: return QStringLiteral("Takeoff roll");
        case Step::InitialClimb: return QStringLiteral("Initial climb");
        case Step::Cruise: return QStringLiteral("Cruise");
        case Step::Approach: return QStringLiteral("Approach");
        case Step::Landing: return QStringLiteral("Landing");
        case Step::TaxiIn: return QStringLiteral("Taxi in");
    }
    return {};
}

void FlightScenario::start(Step step) {
    advance(step);
}

void FlightScenario::advance(Step next) {
    enter(next);
    publish();
    emit stepChanged(step_);
}

void FlightScenario::enter(Step step) {
    step_ = step;
    elapsed_ = 0.0;
    switch (step) {
        case Step::Parked:
            onGround_ = true;
            parkingBrake_ = true;
            engines_ = false;
            throttle_ = 0.0;
            ias_ = groundSpeed_ = verticalSpeed_ = radioAltitude_ = 0.0;
            speedsSet_ = false;
            break;
        case Step::Taxi:
            onGround_ = true;
            parkingBrake_ = false;
            engines_ = true;
            throttle_ = 10.0;
            ias_ = groundSpeed_ = verticalSpeed_ = radioAltitude_ = 0.0;
            speedsSet_ = true;
            break;
        case Step::TakeoffRoll:
            onGround_ = true;
            parkingBrake_ = false;
            engines_ = true;
            throttle_ = 95.0;
            ias_ = groundSpeed_ = verticalSpeed_ = radioAltitude_ = 0.0;
            speedsSet_ = true;
            break;
        case Step::InitialClimb:
            onGround_ = false;
            parkingBrake_ = false;
            engines_ = true;
            throttle_ = 90.0;
            ias_ = groundSpeed_ = TAKEOFF_ROLL_FINAL_IAS;
            verticalSpeed_ = TAKEOFF_ROTATION_RATE;
            radioAltitude_ = 60.0;
            speedsSet_ = true;
            break;
        case Step::Cruise:
            onGround_ = false;
            parkingBrake_ = false;
            engines_ = true;
            throttle_ = 80.0;
            ias_ = 280.0;
            groundSpeed_ = 450.0;
            verticalSpeed_ = 0.0;
            radioAltitude_ = CRUISE_ALTITUDE - FIELD_ELEVATION;
            speedsSet_ = true;
            break;
        case Step::Approach:
            onGround_ = false;
            parkingBrake_ = false;
            engines_ = true;
            throttle_ = 30.0;
            ias_ = groundSpeed_ = DESCENT_START_SPEED;
            verticalSpeed_ = DESCENT_RATE;
            radioAltitude_ = APPROACH_START_ALTITUDE - FIELD_ELEVATION;
            speedsSet_ = true;
            break;
        case Step::Landing:
            onGround_ = false;
            parkingBrake_ = false;
            engines_ = true;
            throttle_ = 30.0;
            ias_ = groundSpeed_ = APPROACH_SPEED;
            verticalSpeed_ = FLARE_RATE;
            radioAltitude_ = LANDING_START_RA;
            speedsSet_ = true;
            break;
        case Step::TaxiIn:
            onGround_ = true;
            parkingBrake_ = false;
            engines_ = true;
            throttle_ = 10.0;
            ias_ = verticalSpeed_ = radioAltitude_ = 0.0;
            groundSpeed_ = TAXI_SPEED;
            speedsSet_ = true;
            break;
    }
}

void FlightScenario::tick(qint64 elapsedMs) {
    const double dt = static_cast<double>(elapsedMs) / 1000.0 * speedFactor_;
    if (dt <= 0.0) {
        return;
    }
    elapsed_ += dt;
    const auto climb = [this, dt] {
        radioAltitude_ = std::clamp(radioAltitude_ + verticalSpeed_ / 60.0 * dt, 0.0, CRUISE_ALTITUDE);
    };

    std::optional<Step> next;
    switch (step_) {
        case Step::Parked: break;
        case Step::Taxi: groundSpeed_ = approach(groundSpeed_, TAXI_SPEED, 3.0 * dt); break;
        case Step::TakeoffRoll:
            ias_ = groundSpeed_ = std::min(TAKEOFF_ROLL_FINAL_IAS, TAKEOFF_ROLL_FINAL_IAS * elapsed_ / TAKEOFF_ROLL_SECONDS);
            if (onGround_ && ias_ >= VR + LIFTOFF_MARGIN) {
                onGround_ = false;
                verticalSpeed_ = TAKEOFF_ROTATION_RATE;
            }
            if (!onGround_) {
                radioAltitude_ = std::min(radioAltitude_ + verticalSpeed_ / 60.0 * dt, CLIMB_END_RA);
            }
            if (elapsed_ >= TAKEOFF_ROLL_SECONDS) {
                next = Step::InitialClimb;
            }
            break;
        case Step::InitialClimb:
            verticalSpeed_ = approach(verticalSpeed_, INITIAL_CLIMB_RATE, 500.0 * dt);
            ias_ = groundSpeed_ = approach(ias_, DESCENT_START_SPEED, 3.0 * dt);
            climb();
            if (radioAltitude_ >= CLIMB_END_RA) {
                radioAltitude_ = CLIMB_END_RA;
                next = Step::Cruise;
            }
            break;
        case Step::Cruise:
            if (elapsed_ >= CRUISE_SECONDS) {
                next = Step::Approach;
            }
            break;
        case Step::Approach: {
            climb();
            const double span = APPROACH_START_ALTITUDE - FIELD_ELEVATION - LANDING_START_RA;
            const double fraction = std::clamp((radioAltitude_ - LANDING_START_RA) / span, 0.0, 1.0);
            ias_ = groundSpeed_ = APPROACH_SPEED + (DESCENT_START_SPEED - APPROACH_SPEED) * fraction;
            if (radioAltitude_ <= LANDING_START_RA) {
                radioAltitude_ = LANDING_START_RA;
                next = Step::Landing;
            }
            break;
        }
        case Step::Landing:
            if (!onGround_) {
                ias_ = groundSpeed_ = approach(ias_, FINAL_SPEED, 1.0 * dt);
                radioAltitude_ += verticalSpeed_ / 60.0 * dt;
                if (radioAltitude_ <= 0.0) {  // touchdown
                    radioAltitude_ = 0.0;
                    verticalSpeed_ = 0.0;
                    onGround_ = true;
                    throttle_ = 0.0;
                }
            } else {
                ias_ = groundSpeed_ = std::max(0.0, ias_ - ROLLOUT_DECELERATION * dt);
                if (ias_ <= TAXI_SPEED) {
                    next = Step::TaxiIn;
                }
            }
            break;
        case Step::TaxiIn:
            if (elapsed_ >= TAXI_IN_SECONDS) {
                next = Step::Parked;
            }
            break;
    }

    if (next && autoAdvance_) {
        advance(*next);
    } else {
        publish();
    }
}

void FlightScenario::publish() {
    aircraft_.setValue(ON_GROUND, onGround_ ? 1.0 : 0.0);
    aircraft_.setValue(IAS, ias_);
    aircraft_.setValue(GROUND_SPEED, groundSpeed_);
    aircraft_.setValue(VERTICAL_SPEED, verticalSpeed_);
    aircraft_.setValue(RADIO_ALTITUDE, radioAltitude_);
    aircraft_.setValue(INDICATED_ALTITUDE, FIELD_ELEVATION + radioAltitude_);
    aircraft_.setValue(PARKING_BRAKE, parkingBrake_ ? 1.0 : 0.0);
    aircraft_.setValue(THROTTLE_1, throttle_);
    aircraft_.setValue(THROTTLE_2, throttle_);
    aircraft_.setValue(COMBUSTION_1, engines_ ? 1.0 : 0.0);
    aircraft_.setValue(COMBUSTION_2, engines_ ? 1.0 : 0.0);
    aircraft_.setValue(V1_VAR, speedsSet_ ? V1 : 0.0);
    aircraft_.setValue(VR_VAR, speedsSet_ ? VR : 0.0);
    aircraft_.setValue(V2_VAR, speedsSet_ ? V2 : 0.0);
}

}  // namespace vc::testbench
