#include "FlightScenario.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "SimulatedAircraft.h"
#include "aircraft/a32x/A32xVariables.h"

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
constexpr const char* STARTER_1 = "A:GENERAL ENG STARTER:1";
constexpr const char* STARTER_2 = "A:GENERAL ENG STARTER:2";
constexpr const char* IGNITION_1 = "B:ENGINE_IGNITION_1";
constexpr const char* IGNITION_2 = "B:ENGINE_IGNITION_2";
/** Positions of the engine start switches: GND starts the engine, OFF is the rest position */
constexpr double IGNITION_GND = 0.0;
constexpr double IGNITION_OFF = 1.0;
constexpr const char* N2_1 = "A:TURB ENG N2:1";
constexpr const char* N2_2 = "A:TURB ENG N2:2";
constexpr const char* REVERSER_1 = "A:TURB ENG REVERSE NOZZLE PERCENT:1";
constexpr const char* REVERSER_2 = "A:TURB ENG REVERSE NOZZLE PERCENT:2";
constexpr const char* SPEEDBRAKE_HANDLE = "A:SPOILERS HANDLE POSITION";
constexpr const char* SPEEDBRAKE_ARMED = "A:SPOILERS ARMED";
constexpr const char* SELECTED_ALTITUDE = "A:AUTOPILOT ALTITUDE LOCK VAR:3";
/** N2 of a running engine, percent */
constexpr double RUNNING_N2 = 62.0;
/** Speed below which the reversers are stowed in the rollout, knots */
constexpr double REVERSERS_STOW_SPEED = 60.0;
constexpr const char* CENTER_FUEL = "A:FUEL TANK CENTER QUANTITY";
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
        case Step::EngineStart: return QStringLiteral("Engine start");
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

void FlightScenario::setHold(Step step, bool hold) {
    const unsigned bit = 1u << static_cast<unsigned>(step);
    holds_ = hold ? (holds_ | bit) : (holds_ & ~bit);
}

void FlightScenario::goAround() {
    if (step_ != Step::Landing || onGround_ || goAroundClimb_) {
        return;
    }
    goAroundClimb_ = true;
    throttle_ = 95.0;
    publish();
}

void FlightScenario::parkWithEnginesRunning() {
    enter(Step::Parked);
    setEngines(true);
    publish();
    emit stepChanged(step_);
}

void FlightScenario::shutDownEngines() {
    setEngines(false);
    publish();
}

void FlightScenario::setEngines(bool running) {
    engine1_ = engine2_ = running;
    starter1_ = starter2_ = false;
    starterElapsed1_ = starterElapsed2_ = 0.0;
    if (airframe_ == Airframe::A320) {
        n2_[0] = n2_[1] = running ? A320_IDLE_N2 : 0.0;
        // the masters of the cockpit follow (an engine does not run with its master OFF)
        aircraft_.setValue(std::string(a32x::var::EngineMaster1), running ? 1.0 : 0.0);
        aircraft_.setValue(std::string(a32x::var::EngineMaster2), running ? 1.0 : 0.0);
    }
}

void FlightScenario::followStartSwitches(double dt) {
    struct Engine {
        const char* ignition;
        bool& engine;
        bool& starter;
        double& elapsed;
    };
    for (auto& e : {Engine{IGNITION_1, engine1_, starter1_, starterElapsed1_},
                    Engine{IGNITION_2, engine2_, starter2_, starterElapsed2_}}) {
        if (!e.engine && !e.starter && aircraft_.value(e.ignition) == IGNITION_GND) {
            e.starter = true;  // start switch at GND: the starter engages
            e.elapsed = 0.0;
        } else if (e.starter) {
            e.elapsed += dt;
            if (e.elapsed >= STARTER_SECONDS) {
                // starter cutout: the engine runs on its own and the start switch drops back to OFF
                e.starter = false;
                e.engine = true;
                aircraft_.setValue(e.ignition, IGNITION_OFF);
            }
        }
    }
}

void FlightScenario::followFenixApu(double dt) {
    namespace var = a32x::var;
    const bool master = aircraft_.value(std::string(var::ApuMaster)) > 0.5;
    const double counter = aircraft_.value(std::string(var::ApuStart));
    if (!master) {
        apuMasterSeconds_ = 0.0;
        apuStartingSeconds_ = -1.0;
        aircraft_.setValue(std::string(var::ApuAvail), 0.0);
    } else {
        apuMasterSeconds_ += dt;
    }
    if (counter > apuStartCounter_) {
        // a press (the click adds the press and the release): accepted only after the flap time, not while already running
        if (master && apuMasterSeconds_ >= APU_FLAP_SECONDS && apuStartingSeconds_ < 0.0 &&
            aircraft_.value(std::string(var::ApuAvail)) < 0.5) {
            apuStartingSeconds_ = 0.0;
        }
    }
    apuStartCounter_ = counter;
    if (apuStartingSeconds_ >= 0.0) {
        apuStartingSeconds_ += dt;
        if (apuStartingSeconds_ >= APU_START_SECONDS) {
            aircraft_.setValue(std::string(var::ApuAvail), 1.0);
            apuStartingSeconds_ = -1.0;
        }
    }
}

void FlightScenario::followFenixEngines(double dt) {
    namespace var = a32x::var;
    struct Engine {
        std::string_view master;
        bool& engine;
        bool& starter;
        double& elapsed;
    };
    const bool startMode = std::lround(aircraft_.value(std::string(var::EngineMode))) == 2;
    for (auto& e : {Engine{var::EngineMaster1, engine1_, starter1_, starterElapsed1_},
                    Engine{var::EngineMaster2, engine2_, starter2_, starterElapsed2_}}) {
        const bool master = aircraft_.value(std::string(e.master)) > 0.5;
        if (e.engine && !master) {
            e.engine = false;  // master OFF: fuel cut, the engine spools down
        }
        if (!e.engine && !e.starter && master && startMode) {
            e.starter = true;  // ENG MODE IGN/START with the master ON: the start sequence begins
            e.elapsed = 0.0;
        } else if (e.starter) {
            e.elapsed += dt;
            if (!master) {
                e.starter = false;
            } else if (e.elapsed >= STARTER_SECONDS) {
                e.starter = false;  // starter cutout at the end of the sequence: the engine runs on its own
                e.engine = true;
            }
        }
    }
}

void FlightScenario::enter(Step step) {
    step_ = step;
    elapsed_ = 0.0;
    rolloutSpoilers_ = false;
    goAroundClimb_ = false;
    speedbrakeHandle_ = 0.0;
    reversers_ = 0.0;
    selectedAltitude_ = step == Step::Approach || step == Step::Landing ? APPROACH_SELECTED_ALTITUDE : CRUISE_ALTITUDE;
    switch (step) {
        case Step::EngineStart:
            onGround_ = true;
            parkingBrake_ = true;
            setEngines(false);
            throttle_ = 0.0;
            ias_ = groundSpeed_ = verticalSpeed_ = radioAltitude_ = 0.0;
            speedsSet_ = true;
            break;
        case Step::Parked:
            onGround_ = true;
            parkingBrake_ = true;
            setEngines(false);
            throttle_ = 0.0;
            ias_ = groundSpeed_ = verticalSpeed_ = radioAltitude_ = 0.0;
            speedsSet_ = false;
            break;
        case Step::Taxi:
            onGround_ = true;
            parkingBrake_ = false;
            setEngines(true);
            throttle_ = 10.0;
            ias_ = groundSpeed_ = verticalSpeed_ = radioAltitude_ = 0.0;
            speedsSet_ = true;
            break;
        case Step::TakeoffRoll:
            onGround_ = true;
            parkingBrake_ = false;
            setEngines(true);
            throttle_ = 95.0;
            ias_ = groundSpeed_ = verticalSpeed_ = radioAltitude_ = 0.0;
            speedsSet_ = true;
            break;
        case Step::InitialClimb:
            onGround_ = false;
            parkingBrake_ = false;
            setEngines(true);
            throttle_ = 90.0;
            ias_ = groundSpeed_ = TAKEOFF_ROLL_FINAL_IAS;
            verticalSpeed_ = TAKEOFF_ROTATION_RATE;
            radioAltitude_ = 60.0;
            speedsSet_ = true;
            break;
        case Step::Cruise:
            onGround_ = false;
            parkingBrake_ = false;
            setEngines(true);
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
            setEngines(true);
            throttle_ = 30.0;
            ias_ = groundSpeed_ = DESCENT_START_SPEED;
            verticalSpeed_ = DESCENT_RATE;
            radioAltitude_ = APPROACH_START_ALTITUDE - FIELD_ELEVATION;
            speedsSet_ = true;
            break;
        case Step::Landing:
            onGround_ = false;
            parkingBrake_ = false;
            setEngines(true);
            throttle_ = 30.0;
            ias_ = groundSpeed_ = APPROACH_SPEED;
            verticalSpeed_ = FLARE_RATE;
            radioAltitude_ = LANDING_START_RA;
            speedsSet_ = true;
            break;
        case Step::TaxiIn:
            onGround_ = true;
            parkingBrake_ = false;
            setEngines(true);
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
    if (!onGround_) {
        centerFuel_ = std::max(0.0, centerFuel_ - CENTER_FUEL_BURN_GALLONS_PER_SECOND * dt);
    }
    const auto climb = [this, dt] {
        radioAltitude_ = std::clamp(radioAltitude_ + verticalSpeed_ / 60.0 * dt, 0.0, CRUISE_ALTITUDE);
    };

    if (airframe_ == Airframe::A320) {
        followFenixApu(dt);
        if (followStartSwitches_) {
            followFenixEngines(dt);
        }
        // the engines spool up with the starter and down after the shutdown
        const bool running[2] = {engine1_, engine2_};
        const bool starting[2] = {starter1_, starter2_};
        const double elapsed[2] = {starterElapsed1_, starterElapsed2_};
        for (int i = 0; i < 2; ++i) {
            const double target = running[i] ? A320_IDLE_N2
                                  : starting[i] ? A320_IDLE_N2 * std::clamp(elapsed[i] / STARTER_SECONDS, 0.0, 1.0)
                                                : 0.0;
            n2_[i] = target >= n2_[i] ? target : std::max(target, n2_[i] - 6.0 * dt);
        }
    }

    std::optional<Step> next;
    switch (step_) {
        case Step::Parked:
            if (followStartSwitches_ && airframe_ == Airframe::B38m) {
                followStartSwitches(dt);
            }
            break;
        case Step::EngineStart:
            if (followStartSwitches_) {
                if (airframe_ == Airframe::B38m) {
                    followStartSwitches(dt);
                }
                break;
            }
            // engine 2 first, then engine 1; the step then waits for the user (before taxi)
            starter2_ = elapsed_ < STARTER_SECONDS;
            engine2_ = elapsed_ >= STARTER_SECONDS;
            starter1_ = elapsed_ >= ENGINE_START_INTERVAL && elapsed_ < ENGINE_START_INTERVAL + STARTER_SECONDS;
            engine1_ = elapsed_ >= ENGINE_START_INTERVAL + STARTER_SECONDS;
            if (airframe_ == Airframe::A320) {
                starterElapsed1_ = std::max(0.0, elapsed_ - ENGINE_START_INTERVAL);
                starterElapsed2_ = elapsed_;
                aircraft_.setValue(std::string(a32x::var::EngineMode), 2.0);
                aircraft_.setValue(std::string(a32x::var::EngineMaster2), 1.0);
                aircraft_.setValue(std::string(a32x::var::EngineMaster1), elapsed_ >= ENGINE_START_INTERVAL ? 1.0 : 0.0);
            }
            break;
        case Step::Taxi: groundSpeed_ = approach(groundSpeed_, TAXI_SPEED, 3.0 * dt); break;
        case Step::TakeoffRoll:
            ias_ = groundSpeed_ = std::min(TAKEOFF_ROLL_FINAL_IAS, TAKEOFF_ROLL_FINAL_IAS * elapsed_ / TAKEOFF_ROLL_SECONDS);
            if (onGround_ && ias_ >= VR + LIFTOFF_MARGIN) {
                onGround_ = false;
                verticalSpeed_ = TAKEOFF_ROTATION_RATE;
            }
            if (!onGround_) {
                radioAltitude_ = std::min(radioAltitude_ + verticalSpeed_ / 60.0 * dt, climbEnd_);
            }
            if (elapsed_ >= TAKEOFF_ROLL_SECONDS) {
                next = Step::InitialClimb;
            }
            break;
        case Step::InitialClimb:
            verticalSpeed_ = approach(verticalSpeed_, INITIAL_CLIMB_RATE, 500.0 * dt);
            ias_ = groundSpeed_ = approach(ias_, DESCENT_START_SPEED, 3.0 * dt);
            climb();
            if (radioAltitude_ >= climbEnd_) {
                radioAltitude_ = climbEnd_;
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
            if (goAroundClimb_) {
                verticalSpeed_ = approach(verticalSpeed_, GO_AROUND_RATE, 1500.0 * dt);
                ias_ = groundSpeed_ = approach(ias_, 170.0, 3.0 * dt);
                radioAltitude_ += verticalSpeed_ / 60.0 * dt;
                if (radioAltitude_ >= GO_AROUND_TOP) {  // the second approach
                    radioAltitude_ = GO_AROUND_TOP;
                    verticalSpeed_ = FLARE_RATE;
                    ias_ = groundSpeed_ = APPROACH_SPEED;
                    throttle_ = 30.0;
                    goAroundClimb_ = false;
                }
            } else if (!onGround_) {
                ias_ = groundSpeed_ = approach(ias_, FINAL_SPEED, 1.0 * dt);
                radioAltitude_ += verticalSpeed_ / 60.0 * dt;
                if (radioAltitude_ <= 0.0) {  // touchdown: speedbrakes up, reversers
                    radioAltitude_ = 0.0;
                    verticalSpeed_ = 0.0;
                    onGround_ = true;
                    throttle_ = 0.0;
                    speedbrakeHandle_ = 100.0;
                    reversers_ = 100.0;
                    rolloutSpoilers_ = true;
                }
            } else {
                ias_ = groundSpeed_ = std::max(0.0, ias_ - ROLLOUT_DECELERATION * dt);
                if (ias_ <= REVERSERS_STOW_SPEED) {
                    reversers_ = 0.0;
                }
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

    if (next && autoAdvance_ && (holds_ & (1u << static_cast<unsigned>(step_))) == 0) {
        advance(*next);
    } else {
        publish();
    }
}

double FlightScenario::fenixThrustLever() const {
    constexpr double REVERSE = 1.0;
    constexpr double IDLE = 2.0;
    constexpr double CLIMB = 3.0;
    switch (step_) {
        case Step::TakeoffRoll: return takeoffDetent_;
        case Step::InitialClimb: return radioAltitude_ < A320_THRUST_REDUCTION_RA ? takeoffDetent_ : CLIMB;
        case Step::Cruise: return CLIMB;
        case Step::Landing:
            if (goAroundClimb_) return takeoffDetent_;
            return onGround_ && reversers_ > 0.0 ? REVERSE : IDLE;
        default: return IDLE;
    }
}

void FlightScenario::publishFenix() {
    namespace var = a32x::var;
    const auto set = [this](std::string_view name, double value) { aircraft_.setValue(std::string(name), value); };
    set(var::OnGround, onGround_ ? 1.0 : 0.0);
    set(var::IndicatedAirspeed, ias_);
    set(var::GroundSpeed, groundSpeed_);
    set(var::VerticalSpeed, verticalSpeed_);
    set(var::RadioAltitude, radioAltitude_);
    set(var::IndicatedAltitude, FIELD_ELEVATION + radioAltitude_);
    set(var::PressureAltitude, FIELD_ELEVATION + radioAltitude_);
    set(var::ParkingBrake, parkingBrake_ ? 1.0 : 0.0);
    set(var::Pitch, onGround_ ? 0.0 : 3.0);
    set(var::Bank, 0.0);
    const double lever = fenixThrustLever();
    set(var::ThrottleLeft, lever);
    set(var::ThrottleRight, lever);
    const bool running[2] = {engine1_, engine2_};
    const bool starting[2] = {starter1_, starter2_};
    const std::string_view combustion[2] = {var::Engine1Combustion, var::Engine2Combustion};
    const std::string_view n1[2] = {var::Engine1N1, var::Engine2N1};
    const std::string_view n2[2] = {var::Engine1N2, var::Engine2N2};
    for (int i = 0; i < 2; ++i) {
        set(combustion[i], running[i] || (starting[i] && n2_[i] >= 20.0) ? 1.0 : 0.0);
        set(n2[i], n2_[i]);
        set(n1[i], running[i] ? (lever >= 3.5 ? 88.0 : lever >= 2.5 ? 75.0 : 22.0) : n2_[i] * 0.3);
    }
    // the ground spoilers come out at the touchdown when armed (lever 0) and go in when the lever is retracted
    const double speedbrake = aircraft_.value(std::string(var::Speedbrake));
    set(var::SpoilersLeft, (rolloutSpoilers_ && speedbrake < 0.5) || speedbrake > 1.5 ? 100.0 : 0.0);
    set(var::Reverser1, reversers_);
    set(var::Reverser2, reversers_);
    set(var::FcuAltitude, selectedAltitude_);
    set(var::PerfV1, speedsSet_ ? V1 : 0.0);
    set(var::PerfVr, speedsSet_ ? VR : 0.0);
    set(var::PerfV2, speedsSet_ ? V2 : 0.0);
}

void FlightScenario::publish() {
    if (airframe_ == Airframe::A320) {
        publishFenix();
        return;
    }
    aircraft_.setValue(ON_GROUND, onGround_ ? 1.0 : 0.0);
    aircraft_.setValue(IAS, ias_);
    aircraft_.setValue(GROUND_SPEED, groundSpeed_);
    aircraft_.setValue(VERTICAL_SPEED, verticalSpeed_);
    aircraft_.setValue(RADIO_ALTITUDE, radioAltitude_);
    aircraft_.setValue(INDICATED_ALTITUDE, FIELD_ELEVATION + radioAltitude_);
    aircraft_.setValue(PARKING_BRAKE, parkingBrake_ ? 1.0 : 0.0);
    aircraft_.setValue(THROTTLE_1, throttle_);
    aircraft_.setValue(THROTTLE_2, throttle_);
    aircraft_.setValue(COMBUSTION_1, engine1_ ? 1.0 : 0.0);
    aircraft_.setValue(COMBUSTION_2, engine2_ ? 1.0 : 0.0);
    aircraft_.setValue(N2_1, engine1_ ? RUNNING_N2 : (starter1_ ? 25.0 : 0.0));
    aircraft_.setValue(N2_2, engine2_ ? RUNNING_N2 : (starter2_ ? 25.0 : 0.0));
    aircraft_.setValue(STARTER_1, starter1_ ? 1.0 : 0.0);
    aircraft_.setValue(STARTER_2, starter2_ ? 1.0 : 0.0);
    aircraft_.setValue(REVERSER_1, reversers_);
    aircraft_.setValue(REVERSER_2, reversers_);
    aircraft_.setValue(SPEEDBRAKE_HANDLE, speedbrakeHandle_);
    if (step_ == Step::TaxiIn) {
        // the pilot flying stows the speedbrake lever after the rollout
        aircraft_.setValue(SPEEDBRAKE_ARMED, 0.0);
    }
    aircraft_.setValue(SELECTED_ALTITUDE, selectedAltitude_);
    aircraft_.setValue(CENTER_FUEL, centerFuel_);
    aircraft_.setValue(V1_VAR, speedsSet_ ? V1 : 0.0);
    aircraft_.setValue(VR_VAR, speedsSet_ ? VR : 0.0);
    aircraft_.setValue(V2_VAR, speedsSet_ ? V2 : 0.0);
}

}  // namespace vc::testbench
