#include <cmath>

#include <gtest/gtest.h>

#include "FlightScenario.h"
#include "FenixAircraft.h"
#include "SimulatedAircraft.h"
#include "aircraft/a32x/A32xVariables.h"

using vc::testbench::FlightScenario;
using vc::testbench::SimulatedAircraft;
using Step = FlightScenario::Step;

namespace {

constexpr const char* ON_GROUND = "A:SIM ON GROUND";
constexpr const char* IAS = "A:AIRSPEED INDICATED";
constexpr const char* GS = "A:GROUND VELOCITY";
constexpr const char* VS = "A:VERTICAL SPEED";
constexpr const char* RA = "A:PLANE ALT ABOVE GROUND MINUS CG";
constexpr const char* BRAKE = "A:BRAKE PARKING POSITION";

void run(FlightScenario& scenario, double seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 10); ++i) {
        scenario.tick(100);
    }
}

}  // namespace

TEST(FlightScenario, ParkedHasTheBrakeSetAndNoSpeed) {
    SimulatedAircraft sim;
    FlightScenario scenario(sim);
    scenario.start(Step::Parked);
    EXPECT_EQ(sim.value(ON_GROUND), 1.0);
    EXPECT_EQ(sim.value(BRAKE), 1.0);
    EXPECT_EQ(sim.value(GS), 0.0);
}

TEST(FlightScenario, TaxiReachesTaxiSpeedAndStaysThere) {
    SimulatedAircraft sim;
    FlightScenario scenario(sim);
    scenario.start(Step::Taxi);
    run(scenario, 30);
    EXPECT_EQ(scenario.step(), Step::Taxi);
    EXPECT_EQ(sim.value(GS), 15.0);
    EXPECT_EQ(sim.value(BRAKE), 0.0);
    EXPECT_EQ(sim.value("L:AIRLINER_V1_SPEED"), 140.0);
    EXPECT_EQ(sim.value("L:AIRLINER_VR_SPEED"), 145.0);
}

TEST(FlightScenario, TakeoffRollRampsUpAndLiftsOff) {
    SimulatedAircraft sim;
    FlightScenario scenario(sim);
    scenario.setAutoAdvance(false);
    scenario.start(Step::TakeoffRoll);
    run(scenario, 17.5);
    EXPECT_NEAR(sim.value(IAS), 80.0, 1.0);
    EXPECT_EQ(sim.value(ON_GROUND), 1.0);
    run(scenario, 20);
    EXPECT_NEAR(sim.value(IAS), 160.0, 0.01);
    EXPECT_EQ(sim.value(ON_GROUND), 0.0);
    EXPECT_GT(sim.value(VS), 0.0);
    EXPECT_GT(sim.value(RA), 0.0);
}

TEST(FlightScenario, SpeedFactorShortensTheRoll) {
    SimulatedAircraft sim;
    FlightScenario scenario(sim);
    scenario.setAutoAdvance(false);
    scenario.setSpeedFactor(5.0);
    scenario.start(Step::TakeoffRoll);
    run(scenario, 7);
    EXPECT_NEAR(sim.value(IAS), 160.0, 0.01);
}

TEST(FlightScenario, FullFlightEndsParked) {
    SimulatedAircraft sim;
    FlightScenario scenario(sim);
    scenario.setSpeedFactor(5.0);
    scenario.start(Step::TakeoffRoll);
    bool cruised = false;
    for (int i = 0; i < 100000 && scenario.step() != Step::Parked; ++i) {
        scenario.tick(100);
        cruised = cruised || scenario.step() == Step::Cruise;
    }
    EXPECT_TRUE(cruised);
    EXPECT_EQ(scenario.step(), Step::Parked);
    EXPECT_EQ(sim.value(ON_GROUND), 1.0);
    EXPECT_EQ(sim.value(BRAKE), 1.0);
    EXPECT_EQ(sim.value(IAS), 0.0);
}

TEST(FlightScenario, GearAndFlapsAreLeftToTheCrew) {
    SimulatedAircraft sim;
    FlightScenario scenario(sim);
    scenario.setSpeedFactor(5.0);
    scenario.start(Step::TakeoffRoll);
    for (int i = 0; i < 100000 && scenario.step() != Step::Parked; ++i) {
        scenario.tick(100);
    }
    EXPECT_TRUE(std::isnan(sim.value("A:GEAR HANDLE POSITION")));
    EXPECT_TRUE(std::isnan(sim.value("A:FLAPS HANDLE INDEX")));
}

TEST(FlightScenario, EngineStartsWhenItsStartSwitchGoesToGndAndTheSwitchDropsBackToOff) {
    SimulatedAircraft sim;
    FlightScenario scenario(sim);
    scenario.setEngineStartFollowsSwitches(true);
    scenario.start(Step::Parked);
    sim.setValue("B:ENGINE_IGNITION_1", 1.0);
    sim.setValue("B:ENGINE_IGNITION_2", 1.0);
    run(scenario, 20.0);
    // nothing starts by itself
    EXPECT_EQ(sim.value("A:GENERAL ENG COMBUSTION:1"), 0.0);
    EXPECT_EQ(sim.value("A:GENERAL ENG COMBUSTION:2"), 0.0);

    // engine 2 only: the starter engages, then the engine runs and the starter cuts out
    sim.setValue("B:ENGINE_IGNITION_2", 0.0);
    run(scenario, 1.0);
    EXPECT_EQ(sim.value("A:GENERAL ENG STARTER:2"), 1.0);
    EXPECT_EQ(sim.value("A:GENERAL ENG COMBUSTION:2"), 0.0);
    run(scenario, FlightScenario::STARTER_SECONDS);
    EXPECT_EQ(sim.value("A:GENERAL ENG STARTER:2"), 0.0);
    EXPECT_EQ(sim.value("A:GENERAL ENG COMBUSTION:2"), 1.0);
    EXPECT_GT(sim.value("A:TURB ENG N2:2"), 50.0);
    EXPECT_EQ(sim.value("B:ENGINE_IGNITION_2"), 1.0);
    EXPECT_EQ(sim.value("A:GENERAL ENG COMBUSTION:1"), 0.0);
    EXPECT_EQ(sim.value("A:GENERAL ENG STARTER:1"), 0.0);
}

// --- the Fenix A320 -------------------------------------------------------------------------------------------------------

namespace {

namespace fx = vc::a32x::var;

double fenix(const SimulatedAircraft& sim, std::string_view name) {
    return sim.value(std::string(name));
}

/** A scenario of the parked Fenix whose engines follow ENG MODE and the masters */
struct FenixFixture {
    SimulatedAircraft sim;
    FlightScenario scenario{sim};
    FenixFixture() {
        sim.setPreset(SimulatedAircraft::PRESET_FENIX_A320);
        scenario.setAirframe(FlightScenario::Airframe::A320);
        vc::testbench::initializeParkedFenix(sim);
        scenario.setEngineStartFollowsSwitches(true);
        scenario.start(Step::Parked);
    }
};

}  // namespace

TEST(FenixScenario, NothingStartsWithoutTheModeAndTheMaster) {
    FenixFixture f;
    f.sim.setValue(std::string(fx::EngineMaster2), 1.0);  // mode NORM: no start
    run(f.scenario, 20);
    EXPECT_EQ(fenix(f.sim, fx::Engine2Combustion), 0.0);
    EXPECT_EQ(fenix(f.sim, fx::Engine2N2), 0.0);
}

TEST(FenixScenario, TheEngineStartsWithEngModeAndTheMasterAndN2RisesToIdle) {
    FenixFixture f;
    f.sim.setValue(std::string(fx::EngineMode), 2.0);
    f.sim.setValue(std::string(fx::EngineMaster2), 1.0);
    run(f.scenario, FlightScenario::STARTER_SECONDS / 2);
    EXPECT_GT(fenix(f.sim, fx::Engine2N2), 20.0);
    EXPECT_LT(fenix(f.sim, fx::Engine2N2), FlightScenario::A320_IDLE_N2);
    EXPECT_EQ(fenix(f.sim, fx::Engine2Combustion), 1.0);
    run(f.scenario, FlightScenario::STARTER_SECONDS);
    EXPECT_EQ(fenix(f.sim, fx::Engine2N2), FlightScenario::A320_IDLE_N2);
    // engine 1 was not started
    EXPECT_EQ(fenix(f.sim, fx::Engine1Combustion), 0.0);
    EXPECT_EQ(fenix(f.sim, fx::Engine1N2), 0.0);
    // the engine goes on running when the selector goes back to NORM
    f.sim.setValue(std::string(fx::EngineMode), 1.0);
    run(f.scenario, 10);
    EXPECT_EQ(fenix(f.sim, fx::Engine2Combustion), 1.0);
}

TEST(FenixScenario, TheMasterOffShutsTheEngineDownAndN2Decays) {
    FenixFixture f;
    f.sim.setValue(std::string(fx::EngineMode), 2.0);
    f.sim.setValue(std::string(fx::EngineMaster1), 1.0);
    run(f.scenario, FlightScenario::STARTER_SECONDS + 2);
    ASSERT_EQ(fenix(f.sim, fx::Engine1Combustion), 1.0);
    f.sim.setValue(std::string(fx::EngineMaster1), 0.0);
    run(f.scenario, 1);
    EXPECT_EQ(fenix(f.sim, fx::Engine1Combustion), 0.0);
    EXPECT_GT(fenix(f.sim, fx::Engine1N2), 0.0);  // spooling down
    run(f.scenario, 20);
    EXPECT_EQ(fenix(f.sim, fx::Engine1N2), 0.0);
}

TEST(FenixScenario, ThrustLeversFollowTheDetentOfEachStep) {
    FenixFixture f;
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 2.0);  // idle
    f.scenario.setAutoAdvance(false);
    f.scenario.start(Step::TakeoffRoll);
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 4.0);  // FLX/MCT
    EXPECT_EQ(fenix(f.sim, fx::ThrottleRight), 4.0);
    f.scenario.setTakeoffDetent(5.0);
    f.scenario.start(Step::TakeoffRoll);
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 5.0);  // TOGA
    f.scenario.start(Step::Cruise);
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 3.0);  // CL
    f.scenario.start(Step::Approach);
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 2.0);
}

TEST(FenixScenario, TheThrustIsReducedAtTheThrustReductionHeight) {
    FenixFixture f;
    f.scenario.start(Step::InitialClimb);
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 4.0);
    run(f.scenario, 60);
    EXPECT_GT(fenix(f.sim, fx::RadioAltitude), FlightScenario::A320_THRUST_REDUCTION_RA);
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 3.0);
}

TEST(FenixScenario, TheTouchdownDeploysTheSpoilersOnlyWhenArmedAndSelectsReverse) {
    for (const double lever : {0.0, 1.0}) {  // armed, retracted
        FenixFixture f;
        f.scenario.setAutoAdvance(false);
        f.sim.setValue(std::string(fx::Speedbrake), lever);
        f.scenario.start(Step::Landing);
        for (int i = 0; i < 4000 && fenix(f.sim, fx::OnGround) == 0.0; ++i) {
            f.scenario.tick(100);
        }
        run(f.scenario, 1);
        ASSERT_EQ(fenix(f.sim, fx::OnGround), 1.0);
        EXPECT_EQ(fenix(f.sim, fx::SpoilersLeft), lever == 0.0 ? 100.0 : 0.0) << lever;
        EXPECT_EQ(fenix(f.sim, fx::Reverser1), 100.0);
        EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 1.0);  // reverse
        // retracting the lever brings the spoilers in
        f.sim.setValue(std::string(fx::Speedbrake), 1.0);
        f.scenario.tick(100);
        EXPECT_EQ(fenix(f.sim, fx::SpoilersLeft), 0.0);
    }
}

TEST(FenixScenario, TheReversersAreStowedAndTheLeversIdleBelowSixtyKnots) {
    FenixFixture f;
    f.scenario.setAutoAdvance(false);
    f.scenario.start(Step::Landing);
    run(f.scenario, 200);
    for (int i = 0; i < 400 && fenix(f.sim, fx::IndicatedAirspeed) > 55.0; ++i) {
        f.scenario.tick(100);
    }
    EXPECT_EQ(fenix(f.sim, fx::Reverser1), 0.0);
    EXPECT_EQ(fenix(f.sim, fx::ThrottleLeft), 2.0);
}

TEST(FenixScenario, TheAutomaticEngineStartRunsBothEnginesWithTheirMasters) {
    FenixFixture f;
    f.scenario.setEngineStartFollowsSwitches(false);
    f.scenario.start(Step::EngineStart);
    run(f.scenario, 40);
    EXPECT_EQ(fenix(f.sim, fx::Engine1Combustion), 1.0);
    EXPECT_EQ(fenix(f.sim, fx::Engine2Combustion), 1.0);
    EXPECT_EQ(fenix(f.sim, fx::Engine1N2), FlightScenario::A320_IDLE_N2);
    EXPECT_EQ(fenix(f.sim, fx::EngineMaster1), 1.0);
    EXPECT_EQ(fenix(f.sim, fx::EngineMaster2), 1.0);
}

TEST(FenixScenario, TheTakeoffSpeedsAreSetFromTheTaxiOn) {
    FenixFixture f;
    EXPECT_EQ(fenix(f.sim, fx::PerfV1), 0.0);
    f.scenario.start(Step::Taxi);
    EXPECT_EQ(fenix(f.sim, fx::PerfV1), FlightScenario::V1);
    EXPECT_EQ(fenix(f.sim, fx::PerfV2), FlightScenario::V2);
    EXPECT_EQ(fenix(f.sim, fx::ParkingBrake), 0.0);
}

TEST(FenixScenario, FullFlightEndsParked) {
    FenixFixture f;
    f.scenario.setSpeedFactor(5.0);
    f.scenario.start(Step::TakeoffRoll);
    bool cruised = false;
    for (int i = 0; i < 100000 && f.scenario.step() != Step::Parked; ++i) {
        f.scenario.tick(100);
        cruised = cruised || f.scenario.step() == Step::Cruise;
        ASSERT_GE(fenix(f.sim, fx::IndicatedAltitude), FlightScenario::FIELD_ELEVATION);
    }
    EXPECT_TRUE(cruised);
    EXPECT_EQ(f.scenario.step(), Step::Parked);
    EXPECT_EQ(fenix(f.sim, fx::OnGround), 1.0);
    EXPECT_EQ(fenix(f.sim, fx::ParkingBrake), 1.0);
}
