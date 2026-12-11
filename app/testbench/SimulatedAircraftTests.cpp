#include <cmath>

#include <gtest/gtest.h>

#include "FenixAircraft.h"
#include "SimulatedAircraft.h"
#include "aircraft/a32x/A32xVariables.h"

using namespace vc;
using testbench::SimulatedAircraft;
using domain::CockpitAction;

namespace {

constexpr const char* GEAR = "A:GEAR HANDLE POSITION";
constexpr const char* FLAPS = "A:FLAPS HANDLE INDEX";

}  // namespace

TEST(SimulatedAircraft, StartsConnectedWithTheB38m) {
    SimulatedAircraft sim;
    EXPECT_EQ(sim.connectionState(), app::ConnectionState::Connected);
    ASSERT_TRUE(sim.aircraft());
    EXPECT_EQ(sim.aircraft()->atcModel, "B38M");
    EXPECT_TRUE(sim.simulationRunning());
}

TEST(SimulatedAircraft, NoAircraftInTheMenusOrWhenDisconnected) {
    SimulatedAircraft sim;
    sim.setPreset(2);
    EXPECT_FALSE(sim.aircraft());
    sim.setPreset(0);
    sim.setConnectionState(app::ConnectionState::Disconnected);
    EXPECT_FALSE(sim.aircraft());
}

TEST(SimulatedAircraft, SubscribedVariablesDefaultToZeroButKeepTheirValue) {
    SimulatedAircraft sim;
    sim.setValue("A:X", 5.0);
    sim.subscribe({{"A:X", "feet"}, {"A:Y", "bool"}});
    EXPECT_EQ(sim.variables().read("A:X"), 5.0);
    EXPECT_EQ(sim.variables().read("A:Y"), 0.0);
    EXPECT_TRUE(std::isnan(sim.variables().read("A:Z")));
    EXPECT_EQ(sim.subscribed().size(), 2u);
}

TEST(SimulatedAircraft, GearAndFlapsKeyEventsAreApplied) {
    SimulatedAircraft sim;
    sim.execute({CockpitAction::keyEvent("GEAR_DOWN")});
    EXPECT_EQ(sim.value(GEAR), 1.0);
    sim.execute({CockpitAction::keyEvent("GEAR_UP")});
    EXPECT_EQ(sim.value(GEAR), 0.0);

    sim.execute({CockpitAction::keyEvent("FLAPS_DOWN")});
    EXPECT_EQ(sim.value(FLAPS), 8.0);
    sim.execute({CockpitAction::keyEvent("FLAPS_DECR")});
    EXPECT_EQ(sim.value(FLAPS), 7.0);
    sim.execute({CockpitAction::keyEvent("FLAPS_UP")});
    EXPECT_EQ(sim.value(FLAPS), 0.0);
    sim.execute({CockpitAction::keyEvent("FLAPS_DECR")});
    EXPECT_EQ(sim.value(FLAPS), 0.0);
    sim.execute({CockpitAction::keyEvent("FLAPS_INCR")});
    EXPECT_EQ(sim.value(FLAPS), 1.0);
    sim.execute({CockpitAction::keyEvent("FLAPS_SET", 16383.0 * 5 / 8)});
    EXPECT_EQ(sim.value(FLAPS), 5.0);
}

TEST(SimulatedAircraft, VariablesAndInputEventsAreSetAndEverythingIsLogged) {
    SimulatedAircraft sim;
    sim.execute({CockpitAction::setVariable("L:SWITCH", 1.0), CockpitAction::inputEvent("LIGHT", 2.0)});
    EXPECT_EQ(sim.value("L:SWITCH"), 1.0);
    EXPECT_EQ(sim.value("B:LIGHT"), 2.0);
    EXPECT_EQ(sim.executed().size(), 2u);
}

TEST(SimulatedAircraft, DoorsCloseAndTheGroundServicesToggle) {
    SimulatedAircraft sim;
    // starts at a gate: the main door open, the jetway attached, no stairs
    EXPECT_EQ(sim.value("A:INTERACTIVE POINT OPEN:0"), 1.0);
    EXPECT_EQ(sim.value(SimulatedAircraft::JETWAY_ATTACHED), 1.0);
    sim.setValue("A:INTERACTIVE POINT OPEN:3", 1.0);
    sim.execute({CockpitAction::keyEvent("CLOSE_AIRCRAFT_DOORS", 4.0, 0.0)});
    EXPECT_EQ(sim.value("A:INTERACTIVE POINT OPEN:3"), 0.0);
    EXPECT_EQ(sim.value("A:INTERACTIVE POINT OPEN:0"), 1.0);
    sim.execute({CockpitAction::keyEvent("CLOSE_AIRCRAFT_DOORS", 0.0, 0.0), CockpitAction::keyEvent("TOGGLE_JETWAY")});
    EXPECT_EQ(sim.value("A:INTERACTIVE POINT OPEN:0"), 0.0);
    EXPECT_EQ(sim.value(SimulatedAircraft::JETWAY_ATTACHED), 0.0);
}

TEST(SimulatedAircraft, WeatherRadarSwitchStaysAtItsTwoStablePositions) {
    SimulatedAircraft sim;
    // WEATHER_RADAR_WXR_TEST_NORM: TEST (0) is OFF, NORM (1) is ON; it is not spring-loaded
    sim.execute({CockpitAction::inputEvent("WEATHER_RADAR_WXR_TEST_NORM", 0.0)});
    EXPECT_EQ(sim.value("B:WEATHER_RADAR_WXR_TEST_NORM"), 0.0);
    sim.execute({CockpitAction::inputEvent("WEATHER_RADAR_WXR_TEST_NORM", 1.0)});
    EXPECT_EQ(sim.value("B:WEATHER_RADAR_WXR_TEST_NORM"), 1.0);
}

TEST(SimulatedAircraft, RequestsAreQueuedOnce) {
    SimulatedAircraft sim;
    sim.injectRequest(app::SimulatorRequest::PrimaryButton);
    sim.injectRequest(app::SimulatorRequest::ShowWindow);
    const auto requests = sim.takeRequests();
    ASSERT_EQ(requests.size(), 2u);
    EXPECT_EQ(requests[0], app::SimulatorRequest::PrimaryButton);
    EXPECT_TRUE(sim.takeRequests().empty());
}

TEST(SimulatedAircraft, BindingsAreStored) {
    SimulatedAircraft sim;
    const app::ButtonBinding a{app::ButtonBinding::Kind::SimEvent, "A"};
    const app::ButtonBinding b{app::ButtonBinding::Kind::LocalVariable, "B"};
    sim.bindButtons(a, b);
    EXPECT_EQ(sim.primaryBinding(), a);
    EXPECT_EQ(sim.secondaryBinding(), b);
}

// --- the simulated Fenix A320 -------------------------------------------------------------------------------------------

TEST(SimulatedFenix, TheFenixPresetHasTheIdentityOfTheModule) {
    SimulatedAircraft sim;
    sim.setPreset(SimulatedAircraft::PRESET_FENIX_A320);
    ASSERT_TRUE(sim.aircraft());
    EXPECT_EQ(sim.aircraft()->title, "FenixA320 CFM SL");
    EXPECT_EQ(sim.aircraft()->atcModel, "ATCCOM.AC_MODEL A320.0.text");
    EXPECT_EQ(sim.aircraft()->atcType, "ATCCOM.ATC_NAME AIRBUS.0.text");
}

TEST(SimulatedFenix, TheParkedFenixIsColdAndDarkAndReady) {
    namespace var = vc::a32x::var;
    SimulatedAircraft sim;
    vc::testbench::initializeParkedFenix(sim);
    EXPECT_EQ(sim.value(std::string(var::AircraftType)), 3.0);
    EXPECT_EQ(sim.value(std::string(var::Battery1)), 0.0);
    EXPECT_EQ(sim.value(std::string(var::EngineMode)), 1.0);
    EXPECT_EQ(sim.value(std::string(var::GearLever)), 1.0);
    EXPECT_EQ(sim.value(std::string(var::Speedbrake)), 1.0);
    EXPECT_EQ(sim.value(std::string(var::Flaps)), 0.0);
    EXPECT_EQ(sim.value(std::string(var::ParkingBrake)), 1.0);
}

TEST(SimulatedFenix, SwitchesKeepTheirValueAndPressCountersCount) {
    namespace var = vc::a32x::var;
    SimulatedAircraft sim;
    sim.execute({CockpitAction::setVariable(std::string(var::Flaps), 3.0),
                 CockpitAction::stepVariable(std::string(var::EcamTo), 1.0),
                 CockpitAction::stepVariable(std::string(var::EcamTo), 1.0)});
    EXPECT_EQ(sim.value(std::string(var::Flaps)), 3.0);
    EXPECT_EQ(sim.value(std::string(var::EcamTo)), 2.0);
}

TEST(SimulatedFenix, TheGearFollowsItsLever) {
    namespace var = vc::a32x::var;
    SimulatedAircraft sim;
    sim.execute({CockpitAction::setVariable(std::string(var::GearLever), 0.0)});
    EXPECT_EQ(sim.value(std::string(var::GearPosition)), 0.0);
    sim.execute({CockpitAction::setVariable(std::string(var::GearLever), 1.0)});
    EXPECT_EQ(sim.value(std::string(var::GearPosition)), 1.0);
}

TEST(SimulatedFenix, AnAutobrakeButtonLightsItsLampAndPutsTheOthersOut) {
    namespace var = vc::a32x::var;
    SimulatedAircraft sim;
    const auto lamp = [&](int level) { return sim.value(std::string(var::AutobrakeLamp[level])); };
    // a click is two steps of the counter (press and release): the lamp changes with the press
    const auto click = [&](int level) {
        sim.execute({CockpitAction::stepVariable(std::string(var::Autobrake[level]), 1.0)});
        sim.execute({CockpitAction::stepVariable(std::string(var::Autobrake[level]), 1.0)});
    };
    click(2);
    EXPECT_EQ(lamp(2), 1.0);
    click(1);
    EXPECT_EQ(lamp(1), 1.0);
    EXPECT_EQ(lamp(2), 0.0);
    // pressed again: disarmed
    click(1);
    EXPECT_EQ(lamp(1), 0.0);
    EXPECT_EQ(sim.value(std::string(var::Autobrake[1])), 4.0);
}
