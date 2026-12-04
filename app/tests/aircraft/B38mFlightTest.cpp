// A complete flight of the 737 MAX with the crew: preflight, checklists, flows, orders, callouts, parking.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "aircraft/b38m/B38mSop.h"
#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/checklists/B38mChecklists.h"
#include "aircraft/b38m/checks/FlightControlCheck.h"
#include "aircraft/b38m/flows/B38mFlows.h"
#include "domain/Crew.h"

using namespace vc;
using domain::FlightPhase;
namespace var = b38m::var;

namespace {

/** The aircraft and the crew, the cockpit actions of the crew applied to the aircraft */
class Flight {
public:
    Flight() : crew_(std::make_unique<b38m::B38mSop>()) {
        set(var::OnGround, 1);
        set(var::ParkingBrake, 1);
        set(var::IndicatedAltitude, 600);
        set(var::RadioAltitude, 0);
        set(var::FuelQuantity, 12400);
        set(var::Heading, 270);
        set(var::Qnh, 1013);
        set(var::V1, 140);
        set(var::VR, 145);
        set(var::V2, 150);
    }

    void set(std::string_view name, double value) { aircraft_.set(name, value); }

    /** Advances the time by steps of 100 ms */
    void run(domain::TimeMs ms) {
        for (domain::TimeMs elapsed = 0; elapsed < ms; elapsed += 100) {
            now_ += 100;
            apply(crew_.update(now_, aircraft_, domain::Seat::FirstOfficer, speaking_));
        }
    }

    void press(domain::CrewInput input = domain::CrewInput::Primary) {
        apply(crew_.handle(input, now_, aircraft_, domain::Seat::FirstOfficer));
        run(100);
    }

    /** Presses the primary button until the checklist is completed */
    void readChecklist() {
        press();
        for (int i = 0; i < 30 && crew_.checklistRunner().running(); ++i) {
            if (crew_.checklistRunner().step() == domain::ChecklistStep::AwaitingResponse) {
                press();
            } else {
                run(500);
            }
        }
        ASSERT_FALSE(crew_.checklistRunner().running()) << crew_.checklistRunner().currentItemName().value_or("");
    }

    /** The speech of the crew is being played: the flows wait, a checklist is not complete yet */
    void setSpeaking(bool speaking) { speaking_ = speaking; }

    /** Lets the flows finish */
    void settle() { run(60000); }

    void brief(domain::BriefingKind kind, domain::BriefingValues values) {
        auto output = crew_.performBriefing(kind, values, now_, aircraft_, domain::Seat::FirstOfficer);
        ASSERT_TRUE(output.has_value());
        apply(std::move(*output));
    }

    /** Forces the phase one step back (-1) or forward (+1); false if refused */
    bool step(int direction) {
        auto output = crew_.stepPhase(direction, now_, aircraft_, domain::Seat::FirstOfficer);
        if (!output) {
            return false;
        }
        apply(std::move(*output));
        return true;
    }

    [[nodiscard]] FlightPhase phase() const { return crew_.phase(); }
    [[nodiscard]] std::string nextAction() const {
        return crew_.nextPrimaryAction(now_, aircraft_, domain::Seat::FirstOfficer).label;
    }
    [[nodiscard]] bool said(const std::string& phrase) const {
        return std::find(spoken_.begin(), spoken_.end(), phrase) != spoken_.end();
    }
    [[nodiscard]] double value(std::string_view name) const { return aircraft_.read(name); }
    domain::Crew& crew() { return crew_; }
    [[nodiscard]] const std::vector<std::string>& spoken() const { return spoken_; }

private:
    void apply(domain::CrewOutput output) {
        for (const auto& utterance : output.speech) {
            spoken_.push_back(std::string(domain::toString(utterance.role)) + ":" + utterance.phrase);
            execute(domain::flatten(utterance.actions));
        }
        execute(output.actions);
    }

    void execute(const domain::CockpitActions& actions) {
        for (const auto& action : actions) {
            if (action.kind == domain::CockpitAction::Kind::SetVariable) {
                set(action.name, action.value);
            } else if (action.kind == domain::CockpitAction::Kind::InputEvent) {
                set("B:" + action.name, action.value);
                // the speedbrake lever of the aircraft arms the spoilers
                if ("B:" + action.name == var::SpeedbrakeLever) {
                    set(var::SpeedbrakeArmed, action.value == b38m::speedbrake::Armed ? 1 : 0);
                }
                // the MCP altitude event shows in the selected altitude
                if ("B:" + action.name == var::McpAltitude) {
                    set(var::SelectedAltitude, action.value);
                }
            } else if (action.name == "GEAR_UP") {
                set(var::GearHandleDown, 0);
            } else if (action.name == "GEAR_DOWN") {
                set(var::GearHandleDown, 1);
            } else if (action.name == "FLAPS_SET") {
                set(var::FlapsHandleIndex, std::round(action.value / 16383.0 * 8.0));
            } else if (action.name == "HEADING_BUG_SET") {
                set(var::HeadingBug, action.value);
            } else if (action.name == "KOHLSMAN_SET") {
                // millibars * 16, for the altimeter of the index given
                set(action.value2 == 2.0 ? var::QnhFirstOfficer : var::Qnh, action.value / 16.0);
            }
        }
    }

    domain::Crew crew_;
    domain::VariableSnapshot aircraft_;
    domain::TimeMs now_ = 0;
    bool speaking_ = false;
    std::vector<std::string> spoken_;
};

void startEngines(Flight& flight) {
    flight.set(var::Engine2Starter, 1);
    flight.run(1000);
    flight.set(var::Engine2Starter, 0);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    flight.run(1000);
    flight.set(var::Engine1Starter, 1);
    flight.run(1000);
    flight.set(var::Engine1Starter, 0);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.run(1000);
}

}  // namespace

TEST(B38mFlight, PreflightCountdownEndsWithTheBeforeStartPhase) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    EXPECT_EQ(flight.crew().preflightRemainingMs(), 30 * 60 * 1000);

    // 30 minutes of preflight, accelerated between the flows of the first officer
    for (int i = 0; i < 4000 && flight.phase() == FlightPhase::Preflight; ++i) {
        if (!flight.crew().preflightAccelerated()) {
            flight.crew().togglePreflightAcceleration();
        }
        flight.run(1000);
    }
    EXPECT_EQ(flight.phase(), FlightPhase::BeforeStart);
    EXPECT_TRUE(flight.said("PM:walkaroundGoingOut"));
    EXPECT_TRUE(flight.said("PM:walkaroundBack"));
}

static void completeFlight(bool lastFlight) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::BeaconLight, 0);

    // takeoff briefing during the preflight, then the preflight ends early with the engine start
    EXPECT_TRUE(flight.crew().briefingAvailable(domain::BriefingKind::Takeoff));
    EXPECT_FALSE(flight.crew().briefingAvailable(domain::BriefingKind::Approach));
    flight.brief(domain::BriefingKind::Takeoff, {{"runway", "27L"},
                                                 {"flaps", "5"},
                                                 {"initialAltitude", "FL070"},
                                                 {"qnh", "1020"},
                                                 {"v1", "140"},
                                                 {"cruiseAltitude", "FL350"},
                                                 {"antiIce", "eng"},
                                                 {"landingElevation", "1200"}});
    EXPECT_TRUE(flight.said("PF:brReadyDeparture"));
    EXPECT_EQ(flight.spoken().back(), "PF:brDepartureCompleted");
    // the first officer follows the briefing on the LEGS page of his CDU
    EXPECT_EQ(flight.value("B:FMC_EV_LEGS_2"), 1.0);
    EXPECT_TRUE(flight.said("PF:rwyLeft"));
    EXPECT_FALSE(flight.crew().briefingAvailable(domain::BriefingKind::Takeoff));
    // the QNH is not spoken
    EXPECT_FALSE(flight.said("PF:brQnh"));

    // before start: the preflight is skipped by accelerating it
    for (int i = 0; i < 4000 && flight.phase() == FlightPhase::Preflight; ++i) {
        if (!flight.crew().preflightAccelerated()) {
            flight.crew().togglePreflightAcceleration();
        }
        flight.run(1000);
    }
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeStart);
    // preflight flows of the first officer
    EXPECT_TRUE(flight.said("PF:letsGetStarted"));
    EXPECT_TRUE(flight.said("PM:okay"));
    EXPECT_EQ(flight.value(var::Battery), 0.0);
    EXPECT_EQ(flight.value(var::EmergencyExitLights), b38m::exitLights::Armed);
    EXPECT_EQ(flight.value(var::EmergencyExitLightsCover), b38m::cover::Closed);
    // the test switches have been pushed and released
    EXPECT_EQ(flight.value(var::FireDetectionTest), b38m::test::FireNeutral);
    EXPECT_EQ(flight.value(var::ExtinguisherTest), b38m::test::ExtinguisherNeutral);
    EXPECT_EQ(flight.value(var::StallWarningTest2), b38m::test::Released);
    EXPECT_EQ(flight.value(var::WindowHeatTest), b38m::test::WindowNeutral);
    EXPECT_EQ(flight.value(var::MasterLights), b38m::test::LightsBright);
    EXPECT_EQ(flight.value(var::BatteryCover), b38m::cover::Closed);
    EXPECT_EQ(flight.value(var::GroundPower), b38m::groundPower::On);
    EXPECT_EQ(flight.value(var::CabinUtility), 0.0);
    EXPECT_EQ(flight.value(var::WingAntiIce), 1.0);
    EXPECT_EQ(flight.value(var::IrsLeft), b38m::irs::Nav);
    EXPECT_EQ(flight.value(var::IrsRight), b38m::irs::Nav);
    EXPECT_EQ(flight.value(var::WindowHeatLeftSide), 0.0);
    EXPECT_EQ(flight.value(var::WindowHeatRightForward), 0.0);
    EXPECT_EQ(flight.value(var::HydEngine1Pump), 0.0);
    EXPECT_EQ(flight.value(var::HydElectric2Pump), 1.0);
    EXPECT_EQ(flight.value(var::FlightAltitude), 35000.0);
    EXPECT_EQ(flight.value(var::LandingAltitude), 1200.0);
    EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::Standby);
    EXPECT_EQ(flight.value(var::TcasOrientation), b38m::xpdr::Normal);
    // MCP altitude, heading bug and altimeters as briefed (runway 27L, FL070, QNH 1020)
    EXPECT_EQ(flight.value(var::SelectedAltitude), 7000.0);
    EXPECT_EQ(flight.value(var::HeadingBug), 270.0);
    EXPECT_EQ(flight.value(var::Qnh), 1020.0);
    EXPECT_EQ(flight.value(var::QnhFirstOfficer), 1020.0);
    EXPECT_EQ(flight.nextAction(), "BEFORE START checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:beforeStartChecklistComplete"));
    // the fuel is read out by the captain (user)
    EXPECT_TRUE(flight.said("PF:kilograms"));

    // before start flow with the beacon on: transponder TA/RA (VATSIM policy by default)
    flight.set(var::BeaconLight, 1);
    flight.settle();
    EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::On);
    EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::TaRa);
    EXPECT_EQ(flight.value(var::HydElectric1Pump), 0.0);
    EXPECT_EQ(flight.value(var::HydElectric2Pump), 0.0);

    // engine start
    startEngines(flight);
    EXPECT_TRUE(flight.said("PM:starterCutout"));
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);

    // before taxi flow: probe heat on, takeoff flaps
    flight.settle();
    EXPECT_EQ(flight.value(var::ProbeHeatA), 0.0);
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Continuous);
    EXPECT_EQ(flight.value(var::EngineAntiIce1), 0.0);
    EXPECT_EQ(flight.value(var::EngineAntiIce2), 0.0);
    EXPECT_EQ(flight.value(var::WingAntiIce), 1.0);
    EXPECT_EQ(flight.value(var::ProbeHeatB), 0.0);
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Five);
    EXPECT_EQ(flight.value(var::Autobrake), b38m::autobrake::Rto);

    // flight control check
    EXPECT_EQ(flight.nextAction(), "Flight control check");
    flight.press();
    EXPECT_TRUE(flight.said("PF:flightControlCheck"));
    for (const auto axis : {var::YokeY, var::YokeX, var::RudderPedal}) {
        flight.set(axis, -1);
        flight.run(500);
        flight.set(axis, 1);
        flight.run(500);
        flight.set(axis, 0);
        flight.run(500);
    }
    EXPECT_TRUE(flight.said("PM:fullForward"));
    EXPECT_TRUE(flight.said("PM:neutral"));

    EXPECT_EQ(flight.nextAction(), "BEFORE TAXI checklist");
    flight.readChecklist();

    // taxi
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Taxi);
    EXPECT_EQ(flight.nextAction(), "BEFORE TAKEOFF checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PF:flaps"));

    // line-up and takeoff
    EXPECT_EQ(flight.nextAction(), "Line-up");
    flight.press();
    EXPECT_EQ(flight.phase(), FlightPhase::BeforeTakeoff);
    flight.settle();
    EXPECT_EQ(flight.value(var::PositionLight), b38m::positionLight::StrobeAndSteady);
    // the landing and runway turnoff lights are switched on by the line-up flow (0 = ON), not by the takeoff announcement
    EXPECT_EQ(flight.value(var::LandingLightLeft), 0.0);
    EXPECT_EQ(flight.value(var::LandingLightRight), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 0.0);
    EXPECT_EQ(flight.nextAction(), "Takeoff");
    flight.press();
    EXPECT_EQ(flight.phase(), FlightPhase::Takeoff);
    EXPECT_EQ(flight.value(var::LandingLightLeft), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 0.0);

    flight.set(var::WheelWellLight, 0);
    flight.set(var::WingLight, 0);
    flight.set(var::TimeOfDay, 3);
    flight.set(var::Throttle1, 95);
    flight.set(var::Throttle2, 95);
    for (const double speed : {50.0, 85.0, 141.0, 146.0}) {
        flight.set(var::IndicatedAirspeed, speed);
        flight.set(var::GroundSpeed, speed);
        flight.run(500);
    }
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 1);
    flight.set(var::VerticalSpeed, 2000);
    flight.set(var::RadioAltitude, 100);
    flight.run(500);
    for (const auto* phrase : {"PM:thrustSet", "PM:eightyKnots", "PF:checked", "PM:v1", "PM:rotate", "PM:positiveRate"}) {
        EXPECT_TRUE(flight.said(phrase)) << phrase;
    }
    EXPECT_EQ(flight.nextAction(), "Gear up");
    flight.press();
    EXPECT_EQ(flight.value(var::GearHandleDown), 0.0);

    flight.set(var::RadioAltitude, 1500);
    flight.run(500);
    // takeoff flaps 5: "Flaps 5" is skipped
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    EXPECT_EQ(flight.nextAction(), "Flaps up");
    flight.press();
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), 0.0);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterTakeoff);

    flight.settle();
    EXPECT_EQ(flight.value(var::Autobrake), b38m::autobrake::Off);
    EXPECT_EQ(flight.value(var::WheelWellLight), 1.0);
    EXPECT_EQ(flight.value(var::WingLight), 0.0);
    EXPECT_EQ(flight.nextAction(), "AFTER TAKEOFF checklist");
    flight.readChecklist();
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Climb);

    // climb: one thousand to go, landing lights off above 10000 ft
    flight.set(var::SelectedAltitude, 35000);
    flight.set(var::IndicatedAltitude, 12000);
    flight.set(var::RadioAltitude, 11000);
    flight.settle();
    EXPECT_EQ(flight.value(var::LandingLightLeft), 1.0);
    EXPECT_EQ(flight.value(var::LandingLightRight), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 1.0);
    EXPECT_EQ(flight.value(var::WingLight), 1.0);
    flight.set(var::IndicatedAltitude, 34100);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:oneThousandToGo"));

    // cruise, approach briefing, descent checklist
    flight.set(var::IndicatedAltitude, 35000);
    flight.set(var::VerticalSpeed, 0);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Cruise);
    EXPECT_TRUE(flight.crew().briefingAvailable(domain::BriefingKind::Approach));
    flight.brief(domain::BriefingKind::Approach,
                 {{"runway", "09"}, {"approach", "ILS"}, {"flaps", "30"}, {"autobrake", "max"}, {"vref", "142"},
                  {"minimums", "200"}, {"lastFlight", lastFlight ? "YES" : "NO"}});
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::DescentPreparation);
    // descent preparation flow: autobrake as briefed, then the descent checklist
    flight.settle();
    EXPECT_EQ(flight.value(var::Autobrake), b38m::autobrake::Max);
    EXPECT_EQ(flight.nextAction(), "DESCENT checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PF:vref"));
    EXPECT_TRUE(flight.said("PM:respMax"));

    // descent and approach
    flight.set(var::SelectedAltitude, 3000);
    flight.set(var::VerticalSpeed, -2000);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Descent);
    flight.set(var::IndicatedAltitude, 9000);
    flight.set(var::RadioAltitude, 8000);
    flight.set(var::IndicatedAirspeed, 210);
    flight.settle();
    ASSERT_EQ(flight.phase(), FlightPhase::Approach);
    EXPECT_EQ(flight.value(var::LandingLightLeft), 0.0);
    EXPECT_EQ(flight.value(var::LandingLightRight), 0.0);
    // the runway turnoff lights come on with the gear
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 1.0);
    // night: the wing lights come on with the landing lights
    EXPECT_EQ(flight.value(var::WingLight), 0.0);
    EXPECT_TRUE(flight.said("PM:paSeatsForLanding"));
    EXPECT_EQ(flight.nextAction(), "APPROACH checklist");
    flight.readChecklist();

    flight.set(var::LocalizerReceived, 1);
    flight.set(var::LocalizerDeviation, 40);
    flight.set(var::GlideslopeReceived, 1);
    flight.set(var::GlideslopeDeviation, 100);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:localizerAlive"));
    EXPECT_TRUE(flight.said("PM:glideslopeAlive"));

    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    flight.press();  // flaps 5
    // too fast for the gear: "check speed"
    flight.press();
    EXPECT_TRUE(flight.said("PM:checkSpeed"));
    flight.set(var::IndicatedAirspeed, 170);
    EXPECT_EQ(flight.nextAction(), "Gear down, flaps 15");
    flight.press();
    EXPECT_EQ(flight.value(var::GearHandleDown), 1.0);
    EXPECT_EQ(flight.value(var::SpeedbrakeArmed), 1.0);
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Fifteen);
    flight.run(6000);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 0.0);
    EXPECT_EQ(flight.value(var::TaxiLight), 0.0);
    EXPECT_EQ(flight.value(var::WheelWellLight), 0.0);  // night
    flight.set(var::IndicatedAirspeed, 150);
    EXPECT_EQ(flight.nextAction(), "Flaps 30");
    flight.press();
    EXPECT_EQ(flight.nextAction(), "LANDING checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:landingChecklistComplete"));

    flight.set(var::RadioAltitude, 900);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:oneThousand"));

    // landing and rollout
    flight.set(var::RadioAltitude, 30);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::RadioAltitude, 0);
    flight.set(var::VerticalSpeed, 0);
    flight.set(var::SpeedbrakeHandle, 100);
    flight.set(var::Engine1Reverser, 100);
    flight.set(var::Engine2Reverser, 100);
    flight.set(var::IndicatedAirspeed, 120);
    flight.set(var::GroundSpeed, 120);
    flight.run(500);
    flight.set(var::IndicatedAirspeed, 55);
    flight.run(500);
    for (const auto* phrase : {"PM:speedbrakesUp", "PM:reversersNormal", "PM:sixtyKnots"}) {
        EXPECT_TRUE(flight.said(phrase)) << phrase;
    }

    // runway vacated: after landing flow
    flight.set(var::Engine1Reverser, 0);
    flight.set(var::Engine2Reverser, 0);
    flight.set(var::SpeedbrakeArmed, 0);
    flight.set(var::SpeedbrakeHandle, 0);
    flight.set(var::GroundSpeed, 15);
    flight.set(var::Throttle1, 20);
    flight.set(var::Throttle2, 20);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterLanding);
    flight.settle();
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), 0.0);
    EXPECT_EQ(flight.value(var::PositionLight), b38m::positionLight::Steady);
    EXPECT_EQ(flight.value(var::Autobrake), b38m::autobrake::Off);
    // the APU was started (held at START) and the switch is back to ON
    EXPECT_EQ(flight.value(var::ApuSwitch), b38m::apu::On);
    EXPECT_EQ(flight.value(var::WingLight), 1.0);

    // taxi lights off on request, once clear of the runway
    EXPECT_EQ(flight.value(var::TaxiLight), 0.0);
    EXPECT_EQ(flight.nextAction(), "Taxi lights off");
    flight.press();
    EXPECT_TRUE(flight.said("PF:taxiLightsOff"));
    flight.settle();
    EXPECT_EQ(flight.value(var::TaxiLight), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 1.0);
    EXPECT_EQ(flight.nextAction(), "");

    // parking and shutdown
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Parking);
    flight.set(var::IrsLeft, b38m::irs::Nav);
    flight.set(var::IrsRight, b38m::irs::Nav);
    flight.set(var::Engine1Combustion, 0);
    flight.set(var::Engine2Combustion, 0);
    flight.settle();
    EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::Standby);
    EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::Xpndr);
    EXPECT_EQ(flight.value(var::HydElectric1Pump), 1.0);
    EXPECT_EQ(flight.value(var::TaxiLight), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 1.0);
    EXPECT_EQ(flight.nextAction(), "SHUTDOWN checklist");
    flight.readChecklist();
    flight.run(500);
    if (!lastFlight) {
        // not the last flight of the day: the flight ends without the secure flow and checklist
        EXPECT_EQ(flight.phase(), FlightPhase::Idle);
        flight.settle();
        EXPECT_EQ(flight.value(var::IrsLeft), b38m::irs::Nav);
        EXPECT_EQ(flight.value(var::IrsRight), b38m::irs::Nav);
        EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::Secure));
        return;
    }
    ASSERT_EQ(flight.phase(), FlightPhase::Securing);
    // secure flow, then the secure checklist
    flight.settle();
    EXPECT_EQ(flight.value(var::IrsLeft), b38m::irs::Off);
    EXPECT_EQ(flight.value(var::EmergencyExitLights), b38m::exitLights::Off);
    EXPECT_EQ(flight.value(var::WindowHeatRightSide), 1.0);
    EXPECT_EQ(flight.nextAction(), "SECURE checklist");
    flight.readChecklist();
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::Idle);
}

TEST(B38mFlight, RejectedTakeoffGoesBackToTheTaxi) {
    Flight flight;
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Taxi);

    flight.set(var::Throttle1, 95);
    flight.set(var::Throttle2, 95);
    flight.set(var::IndicatedAirspeed, 90);
    flight.set(var::GroundSpeed, 90);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Takeoff);

    flight.press(domain::CrewInput::Secondary);
    EXPECT_TRUE(flight.said("PF:reject"));
    flight.set(var::Throttle1, 0);
    flight.set(var::Throttle2, 0);
    flight.set(var::IndicatedAirspeed, 10);
    flight.set(var::GroundSpeed, 10);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::Taxi);
}

TEST(B38mFlight, ForcedPhaseForwardSkipsWhatBelongsToThePhasesLeft) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    // the app was restarted with the engines running
    flight.set(var::BeaconLight, 1);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);

    ASSERT_TRUE(flight.step(1));
    EXPECT_EQ(flight.phase(), FlightPhase::BeforeStart);
    EXPECT_EQ(flight.nextAction(), "BEFORE START checklist");
    ASSERT_TRUE(flight.step(1));
    EXPECT_EQ(flight.phase(), FlightPhase::EngineStart);
    flight.run(100);  // both engines are running: the SOP goes on by itself
    EXPECT_EQ(flight.phase(), FlightPhase::AfterStart);
    ASSERT_TRUE(flight.step(1));
    EXPECT_EQ(flight.phase(), FlightPhase::Taxi);

    EXPECT_TRUE(flight.crew().doneChecklists().contains(b38m::checklist::BeforeStart));
    EXPECT_TRUE(flight.crew().doneChecklists().contains(b38m::checklist::BeforeTaxi));
    EXPECT_TRUE(flight.crew().state().isCheckDone(b38m::FLIGHT_CONTROL_CHECK_ID));
    EXPECT_TRUE(flight.crew().state().isFlowDone(b38m::flow::BeforeTaxi));
    EXPECT_EQ(flight.nextAction(), "BEFORE TAKEOFF checklist");
    flight.run(5000);
    EXPECT_EQ(flight.phase(), FlightPhase::Taxi);
    EXPECT_EQ(flight.nextAction(), "BEFORE TAKEOFF checklist");
    EXPECT_FALSE(flight.crew().flowRunner().busy());
}

TEST(B38mFlight, ForcedPhaseBackwardOffersTheChecklistsAgain) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    for (int i = 0; i < 4; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    ASSERT_EQ(flight.phase(), FlightPhase::Taxi);

    ASSERT_TRUE(flight.step(-1));
    EXPECT_EQ(flight.phase(), FlightPhase::AfterStart);
    EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::BeforeTaxi));
    EXPECT_FALSE(flight.crew().state().isCheckDone(b38m::FLIGHT_CONTROL_CHECK_ID));
    EXPECT_EQ(flight.nextAction(), "Flight control check");

    ASSERT_TRUE(flight.step(-1));
    ASSERT_TRUE(flight.step(-1));
    EXPECT_EQ(flight.phase(), FlightPhase::BeforeStart);
    EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::BeforeStart));
    EXPECT_EQ(flight.nextAction(), "BEFORE START checklist");
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::BeforeStart);
}

TEST(B38mFlight, ChecklistIsCompleteOnlyWhenItsLastPhraseHasBeenSaid) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    ASSERT_TRUE(flight.step(1));
    ASSERT_EQ(flight.nextAction(), "BEFORE START checklist");

    flight.setSpeaking(true);
    flight.readChecklist();
    flight.run(2000);
    // everything was read, but the crew member is still saying it
    EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::BeforeStart));
    EXPECT_TRUE(flight.crew().state().busy());
    EXPECT_NE(flight.nextAction(), "Engine start");

    flight.setSpeaking(false);
    flight.run(200);
    EXPECT_TRUE(flight.crew().doneChecklists().contains(b38m::checklist::BeforeStart));
    EXPECT_FALSE(flight.crew().state().busy());
}

TEST(B38mFlight, ForcedPhaseStopsWhatTheCrewIsDoing) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    ASSERT_TRUE(flight.step(1));
    ASSERT_EQ(flight.nextAction(), "BEFORE START checklist");
    flight.press();
    ASSERT_TRUE(flight.crew().checklistRunner().running());
    ASSERT_TRUE(flight.step(1));
    EXPECT_FALSE(flight.crew().checklistRunner().running());
    EXPECT_FALSE(flight.crew().state().busy());
}

TEST(B38mFlight, ForcedPhaseDoesNothingInIdleAndAtTheEnds) {
    Flight flight;
    EXPECT_FALSE(flight.step(1));
    EXPECT_FALSE(flight.step(-1));
    EXPECT_EQ(flight.phase(), FlightPhase::Idle);

    ASSERT_TRUE(flight.crew().startFlight(0));
    EXPECT_FALSE(flight.step(-1));  // Preflight is the first phase
    EXPECT_EQ(flight.phase(), FlightPhase::Preflight);

    int steps = 0;
    while (flight.step(1)) {
        ++steps;
    }
    EXPECT_EQ(steps, 16);
    EXPECT_EQ(flight.phase(), FlightPhase::Securing);
    EXPECT_FALSE(flight.step(1));

    // everything before the securing is done
    EXPECT_TRUE(flight.crew().doneChecklists().contains(b38m::checklist::Shutdown));
    EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::Secure));
}

TEST(B38mFlight, CompleteFlightSecuresTheAircraftOnTheLastFlightOfTheDay) {
    completeFlight(true);
}

TEST(B38mFlight, CompleteFlightEndsAtTheParkingWhenNotTheLastFlight) {
    completeFlight(false);
}

namespace {

/** A flight in the climb with the takeoff briefed for FL350 */
void climbBriefedForFl350(Flight& flight) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, {{"runway", "27L"}, {"flaps", "5"}, {"initialAltitude", "FL070"},
                                                 {"qnh", "1013"}, {"v1", "140"}, {"cruiseAltitude", "FL350"},
                                                 {"antiIce", "off"}, {"landingElevation", "1200"}});
    for (int i = 0; i < 20 && flight.phase() != FlightPhase::Climb; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    ASSERT_EQ(flight.phase(), FlightPhase::Climb);
    flight.set(var::OnGround, 0);
    flight.set(var::SelectedAltitude, 0);  // the MCP variable is not driven by the aircraft
    flight.set(var::VerticalSpeed, 1800);
    flight.set(var::IndicatedAltitude, 30000);
    flight.set(var::PressureAltitude, 30000);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Climb);
}

}  // namespace

TEST(B38mFlight, CruiseIsDetectedAtTheBriefedAltitudeWithoutTheSelectedAltitude) {
    Flight flight;
    climbBriefedForFl350(flight);
    // the indicated altitude depends on the altimeter setting, the pressure altitude does not
    flight.set(var::IndicatedAltitude, 34800);
    flight.set(var::PressureAltitude, 35050);
    flight.set(var::VerticalSpeed, 100);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::Cruise);
}

TEST(B38mFlight, LevelOffBelowTheBriefedCruiseAltitudeIsNotCruise) {
    Flight flight;
    climbBriefedForFl350(flight);
    flight.set(var::IndicatedAltitude, 15000);
    flight.set(var::PressureAltitude, 15000);
    flight.set(var::VerticalSpeed, 0);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::Climb);
}

namespace {

constexpr double LIGHT_ON = 0.0;
constexpr double LIGHT_OFF = 1.0;

void allLightsOn(Flight& flight) {
    for (const auto light : {var::LandingLightLeft, var::LandingLightRight, var::RunwayTurnoffLeft,
                             var::RunwayTurnoffRight, var::TaxiLight, var::WheelWellLight, var::WingLight}) {
        flight.set(light, LIGHT_ON);
    }
}

void stepToPhase(Flight& flight, FlightPhase phase) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    for (int i = 0; i < 20 && flight.phase() != phase; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    ASSERT_EQ(flight.phase(), phase);
}

}  // namespace

TEST(B38mFlight, LightsGoOffAfterGearUpWithoutFlapsOrChecklist) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    allLightsOn(flight);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 1);
    flight.set(var::IndicatedAltitude, 800);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(10000);
    // the gear is down: nothing changes
    EXPECT_EQ(flight.value(var::TaxiLight), LIGHT_ON);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), LIGHT_ON);

    // the pilot retracts the gear himself, the flaps stay where they are and the takeoff is not completed
    flight.set(var::GearHandleDown, 0);
    flight.run(10000);
    EXPECT_NE(flight.phase(), FlightPhase::Climb);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::TaxiLight), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::WheelWellLight), LIGHT_OFF);
    // landing and wing lights stay on until 10000 ft
    EXPECT_EQ(flight.value(var::LandingLightLeft), LIGHT_ON);
    EXPECT_EQ(flight.value(var::WingLight), LIGHT_ON);
    EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::AfterTakeoff));
}

TEST(B38mFlight, LandingAndWingLightsGoOffAboveTenThousandWithoutTheClimbPhase) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    allLightsOn(flight);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 0);
    flight.set(var::IndicatedAltitude, 9000);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(10000);
    EXPECT_EQ(flight.value(var::LandingLightLeft), LIGHT_ON);
    EXPECT_EQ(flight.value(var::WingLight), LIGHT_ON);

    flight.set(var::IndicatedAltitude, 10500);
    flight.run(10000);
    EXPECT_NE(flight.phase(), FlightPhase::Climb);
    EXPECT_EQ(flight.value(var::LandingLightLeft), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::LandingLightRight), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::WingLight), LIGHT_OFF);
}

namespace {

void approachWithGear(Flight& flight, bool night) {
    stepToPhase(flight, FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::TimeOfDay, night ? 3 : 1);
    flight.set(var::GearHandleDown, 0);
    flight.set(var::IndicatedAltitude, 3000);
    flight.set(var::RadioAltitude, 2500);
    flight.set(var::VerticalSpeed, -700);
    for (const auto light : {var::LandingLightLeft, var::LandingLightRight, var::RunwayTurnoffLeft,
                             var::RunwayTurnoffRight, var::TaxiLight, var::WheelWellLight, var::WingLight}) {
        flight.set(light, LIGHT_OFF);
    }
    flight.run(10000);
    // the gear is still up
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::TaxiLight), LIGHT_OFF);
}

}  // namespace

TEST(B38mFlight, GearDownTurnsOnTheTurnoffAndTaxiLightsAndTheWheelWellAtNight) {
    Flight flight;
    approachWithGear(flight, true);
    flight.set(var::GearHandleDown, 1);
    flight.run(10000);
    EXPECT_EQ(flight.phase(), FlightPhase::Approach);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), LIGHT_ON);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), LIGHT_ON);
    EXPECT_EQ(flight.value(var::TaxiLight), LIGHT_ON);
    EXPECT_EQ(flight.value(var::WheelWellLight), LIGHT_ON);
}

TEST(B38mFlight, GearDownLeavesTheWheelWellLightsOffByDay) {
    Flight flight;
    approachWithGear(flight, false);
    flight.set(var::GearHandleDown, 1);
    flight.run(10000);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), LIGHT_ON);
    EXPECT_EQ(flight.value(var::TaxiLight), LIGHT_ON);
    EXPECT_EQ(flight.value(var::WheelWellLight), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::WingLight), LIGHT_OFF);
}

TEST(B38mFlight, TaxiLightsOffFlowLeavesTheWheelWellLightsAlone) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    allLightsOn(flight);
    flight.settle();
    ASSERT_EQ(flight.phase(), FlightPhase::AfterLanding);
    ASSERT_EQ(flight.nextAction(), "Taxi lights off");
    flight.press();
    flight.settle();
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::TaxiLight), LIGHT_OFF);
    EXPECT_EQ(flight.value(var::WheelWellLight), LIGHT_ON);
}
