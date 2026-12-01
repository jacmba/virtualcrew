#include <cmath>

#include <gtest/gtest.h>

#include "FlightScenario.h"
#include "SimulatedAircraft.h"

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
