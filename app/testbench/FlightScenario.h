#pragma once

#include <QObject>
#include <QString>
#include <QtGlobal>

namespace vc::testbench {

class SimulatedAircraft;

/**
 * Scripted flight driving the kinematic variables of a SimulatedAircraft (on ground, speeds, vertical speed, altitudes,
 * parking brake, engines and starters, throttles, V speeds, selected altitude, speedbrake and reversers of the rollout). The gear and the flaps are never moved: they follow the crew's orders.
 *
 * Steps run one after the other when auto advance is on (Parked and Taxi wait for the user: the pilot does the
 * checklists there); each step can also be started on its own. The altitude jumps at the start of Cruise and Approach to
 * keep the flight short. Deterministic: driven only by tick(elapsedMs).
 */
class FlightScenario final : public QObject {
    Q_OBJECT
public:
    enum class Step { Parked, EngineStart, Taxi, TakeoffRoll, InitialClimb, Cruise, Approach, Landing, TaxiIn };
    static constexpr int STEP_COUNT = 9;

    /** Field elevation, feet */
    static constexpr double FIELD_ELEVATION = 500.0;
    static constexpr double V1 = 140.0;
    static constexpr double VR = 145.0;
    static constexpr double V2 = 150.0;
    static constexpr double TAKEOFF_ROLL_SECONDS = 35.0;
    static constexpr double TAKEOFF_ROLL_FINAL_IAS = 160.0;
    static constexpr double TAXI_SPEED = 15.0;
    static constexpr double CRUISE_ALTITUDE = 35000.0;
    static constexpr double CRUISE_SECONDS = 60.0;
    static constexpr double APPROACH_START_ALTITUDE = 10000.0;
    /** Radio altitude at which the approach hands over to the landing, feet */
    static constexpr double LANDING_START_RA = 1500.0;
    /** Go-around: climb rate (fpm) and radio altitude (feet) at which the second approach starts */
    static constexpr double GO_AROUND_RATE = 2000.0;
    static constexpr double GO_AROUND_TOP = 3000.0;
    /**
     * The engines are started by the start switches of the cockpit, as in the aircraft: when the crew sets the start
     * switch of an engine to GND (input event ENGINE_IGNITION_n = 0) its starter engages for STARTER_SECONDS, then
     * the engine runs, the starter cuts out and the switch returns to OFF. Without it (default) the EngineStart step
     * starts engine 2, then engine 1 by itself.
     */
    void setEngineStartFollowsSwitches(bool follow) { followStartSwitches_ = follow; }
    /** Radio altitude at which the initial climb hands over to the cruise, feet */
    static constexpr double CLIMB_END_RA = 3000.0;
    static constexpr double TAXI_IN_SECONDS = 20.0;
    /** Engine start: engine 2 then engine 1, each with its starter engaged for this time, seconds */
    static constexpr double STARTER_SECONDS = 8.0;
    static constexpr double ENGINE_START_INTERVAL = 10.0;
    /** Altitude selected on the MCP for the approach, feet */
    static constexpr double APPROACH_SELECTED_ALTITUDE = 3000.0;
    /** Fuel in the center tank at the start, US gallons (above the 453 kg of the center pumps), burnt in flight */
    static constexpr double CENTER_FUEL_GALLONS = 400.0;
    static constexpr double CENTER_FUEL_BURN_GALLONS_PER_SECOND = 4.0;

    /** The aircraft whose variables the scenario drives: the Asobo 737 MAX (default) or the Fenix A320 family */
    enum class Airframe { B38m, A320 };
    /** Radio altitude above which the thrust levers of the A320 go from FLX/TOGA to CL (thrust reduction), feet */
    static constexpr double A320_THRUST_REDUCTION_RA = 1500.0;
    /** N2 of a running A320 engine, percent */
    static constexpr double A320_IDLE_N2 = 62.0;
    /** A320 APU: the master must have been on this long for a START to be accepted, seconds */
    static constexpr double APU_FLAP_SECONDS = 20.0;
    /** A320 APU: seconds from the START to AVAIL */
    static constexpr double APU_START_SECONDS = 12.0;

    explicit FlightScenario(SimulatedAircraft& aircraft, QObject* parent = nullptr);

    void setAirframe(Airframe airframe) { airframe_ = airframe; }
    [[nodiscard]] Airframe airframe() const { return airframe_; }
    /** A320: thrust lever input of the takeoff, 4 FLX/MCT (default) or 5 TOGA */
    void setTakeoffDetent(double detent) { takeoffDetent_ = detent; }

    [[nodiscard]] static QString stepName(Step step);

    /** Starts a step from its canonical initial state */
    void start(Step step);
    [[nodiscard]] Step step() const { return step_; }

    void setSpeedFactor(double factor) { speedFactor_ = qMax(0.0, factor); }
    [[nodiscard]] double speedFactor() const { return speedFactor_; }
    void setAutoAdvance(bool enabled) { autoAdvance_ = enabled; }
    [[nodiscard]] bool autoAdvance() const { return autoAdvance_; }

    /** A held step does not hand over to the next one by itself (the timeline pilot decides when) */
    void setHold(Step step, bool hold);
    /** Stops on the spot with the brake set, the engines still running (the pilot shuts them down afterwards) */
    void parkWithEnginesRunning();
    void shutDownEngines();
    /**
     * Go-around in the landing step: takeoff thrust, climb at GO_AROUND_RATE up to GO_AROUND_TOP radio altitude, then the
     * descent of the final approach again from there (only once the landing step has not touched down yet)
     */
    void goAround();
    [[nodiscard]] bool goingAround() const { return goAroundClimb_; }
    /** Radio altitude at which the initial climb hands over to the cruise (default CLIMB_END_RA) */
    void setClimbEnd(double radioAltitude) { climbEnd_ = radioAltitude; }

    /** Advances the scenario by elapsedMs of real time (multiplied by the speed factor) */
    void tick(qint64 elapsedMs);

signals:
    void stepChanged(Step step);

private:
    void enter(Step step);
    void advance(Step next);
    void publish();
    void setEngines(bool running);
    void followStartSwitches(double dt);
    /** A320: the engines follow ENG MODE and the masters */
    void followFenixEngines(double dt);
    /**
     * A320: the APU. START (a press of its counter) only works once the master has been on for APU_FLAP_SECONDS (the flap
     * opens first, a START pressed sooner is ignored); the AVAIL lamp lights APU_START_SECONDS after a valid START
     */
    void followFenixApu(double dt);
    void publishFenix();
    [[nodiscard]] double fenixThrustLever() const;

    SimulatedAircraft& aircraft_;
    Step step_ = Step::Parked;
    double speedFactor_ = 1.0;
    bool autoAdvance_ = true;
    unsigned holds_ = 0;
    double climbEnd_ = CLIMB_END_RA;
    /** Seconds in the current step (simulated time) */
    double elapsed_ = 0.0;

    bool onGround_ = true;
    bool parkingBrake_ = true;
    bool engine1_ = false;
    bool engine2_ = false;
    bool starter1_ = false;
    bool starter2_ = false;
    bool followStartSwitches_ = false;
    /** Seconds the starter of each engine has been engaged (start by the start switches) */
    double starterElapsed1_ = 0.0;
    double starterElapsed2_ = 0.0;
    /** Speedbrake handle (percent) and reversers (percent) of the landing rollout */
    double speedbrakeHandle_ = 0.0;
    double centerFuel_ = CENTER_FUEL_GALLONS;
    double reversers_ = 0.0;
    /** Altitude selected on the MCP, feet */
    double selectedAltitude_ = CRUISE_ALTITUDE;
    double throttle_ = 0.0;
    double ias_ = 0.0;
    double groundSpeed_ = 0.0;
    double verticalSpeed_ = 0.0;
    /** Radio altitude, feet */
    double radioAltitude_ = 0.0;
    bool speedsSet_ = false;

    Airframe airframe_ = Airframe::B38m;
    double takeoffDetent_ = 4.0;
    /** A320 APU: seconds with the master on, the START counter last seen, seconds since a valid START (-1: not starting) */
    double apuMasterSeconds_ = 0.0;
    double apuStartCounter_ = 0.0;
    double apuStartingSeconds_ = -1.0;
    /** A320: N2 of the engines (they spool up with the starter and down after the shutdown) */
    double n2_[2] = {0.0, 0.0};
    /** A320: the ground spoilers came out at the touchdown (the lever was armed) */
    bool rolloutSpoilers_ = false;
    bool goAroundClimb_ = false;
};

}  // namespace vc::testbench
