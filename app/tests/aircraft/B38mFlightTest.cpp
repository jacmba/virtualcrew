// A complete flight of the 737 MAX with the crew: preflight, checklists, flows, orders, callouts, parking.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "aircraft/b38m/B38mSop.h"
#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/briefing/B38mBriefing.h"
#include "aircraft/b38m/checklists/B38mChecklists.h"
#include "aircraft/b38m/checks/FlightControlCheck.h"
#include "aircraft/b38m/flows/B38mFlows.h"
#include "application/crew/CabinMonitor.h"
#include "application/crew/DispatcherMonitor.h"
#include "domain/Crew.h"
#include "domain/SessionVariables.h"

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

    /** The pilot flying gives an order of the approach out of sequence (voice recognition) */
    void giveFreeOrder(const std::string& id, const std::string& procedure = "approach") {
        apply(crew_.giveFreeOrder(procedure, id, now_, aircraft_, domain::Seat::FirstOfficer));
        run(100);
    }
    /** "Continue" at the minimums (voice recognition) */
    void continueAtMinimums() {
        apply(crew_.continueAtMinimums(now_, aircraft_, domain::Seat::FirstOfficer));
        run(100);
    }
    [[nodiscard]] const domain::VariableReader& aircraft() const { return aircraft_; }
    /** How many times the gear lever was moved down */
    [[nodiscard]] int gearDownCommands() const { return gearDownCommands_; }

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
    /** The load sheets the dispatcher brought */
    [[nodiscard]] const std::vector<domain::LoadSheet>& loadSheets() const { return loadSheets_; }
    /** Time of the first input event setting a variable to a value, -1 if it never did */
    [[nodiscard]] domain::TimeMs eventTime(std::string_view name, double value, std::size_t occurrence = 0) const {
        std::size_t seen = 0;
        for (const auto& event : events_) {
            if (event.name == name && event.value == value && seen++ == occurrence) {
                return event.at;
            }
        }
        return -1;
    }
    /** Time at which a phrase was first said ("PM:paSeatsForTakeoff"), -1 if never */
    [[nodiscard]] domain::TimeMs speechTime(const std::string& phrase) const {
        for (std::size_t i = 0; i < spoken_.size(); ++i) {
            if (spoken_[i] == phrase) {
                return spokenAt_[i];
            }
        }
        return -1;
    }
    /** The input events executed, in order: "B:NAME=value" */
    [[nodiscard]] const std::vector<std::string>& eventLog() const { return eventLog_; }
    /** Position of a phrase in the speech of the crew ("PF:startEngineTwo"), -1 if never said */
    [[nodiscard]] int speechIndex(const std::string& phrase, int occurrence = 0) const {
        int found = -1;
        int seen = 0;
        for (std::size_t i = 0; i < spoken_.size(); ++i) {
            if (spoken_[i] != phrase) {
                continue;
            }
            if (seen == occurrence) {
                found = static_cast<int>(i);
                break;
            }
            ++seen;
        }
        return found;
    }
    domain::Crew& crew() { return crew_; }
    [[nodiscard]] const std::vector<std::string>& spoken() const { return spoken_; }

private:
    void apply(domain::CrewOutput output) {
        for (const auto& utterance : output.speech) {
            spoken_.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
            spokenAt_.push_back(now_);
            execute(domain::flatten(utterance.actions));
        }
        execute(output.actions);
        if (output.loadSheet) {
            loadSheets_.push_back(*output.loadSheet);
        }
    }

    void execute(const domain::CockpitActions& actions) {
        for (const auto& action : actions) {
            if (action.kind == domain::CockpitAction::Kind::SetVariable) {
                set(action.name, action.value);
            } else if (action.kind == domain::CockpitAction::Kind::InputEvent) {
                set("B:" + action.name, action.value);
                events_.push_back({"B:" + action.name, action.value, now_});
                eventLog_.push_back("B:" + action.name + "=" + std::to_string(static_cast<int>(action.value)));
                // the speedbrake lever of the aircraft arms the spoilers
                if ("B:" + action.name == var::SpeedbrakeLever) {
                    set(var::SpeedbrakeArmed, std::abs(action.value - b38m::speedbrake::Armed) < 0.01 ? 1 : 0);
                }
                // the MCP altitude event shows in the selected altitude
                if ("B:" + action.name == var::McpAltitude) {
                    set(var::SelectedAltitude, action.value);
                }
            } else if (action.name == "GEAR_UP") {
                set(var::GearHandleDown, 0);
            } else if (action.name == "GEAR_DOWN") {
                set(var::GearHandleDown, 1);
                ++gearDownCommands_;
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
    int gearDownCommands_ = 0;
    bool speaking_ = false;
    std::vector<std::string> spoken_;
    std::vector<domain::TimeMs> spokenAt_;
    std::vector<domain::LoadSheet> loadSheets_;
    struct InputEvent {
        std::string name;
        double value;
        domain::TimeMs at;
    };
    std::vector<InputEvent> events_;
    std::vector<std::string> eventLog_;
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

/**
 * The aircraft reacts to the start switch of an engine at GND: the starter engages, then the engine runs, the starter
 * cuts out and the start switch drops back to OFF
 */
void runEngineStart(Flight& flight, int engine) {
    const auto starter = engine == 1 ? var::Engine1Starter : var::Engine2Starter;
    const auto combustion = engine == 1 ? var::Engine1Combustion : var::Engine2Combustion;
    const auto n2 = engine == 1 ? var::Engine1N2 : var::Engine2N2;
    const auto startSwitch = engine == 1 ? var::EngineStartSwitch1 : var::EngineStartSwitch2;
    ASSERT_EQ(flight.value(startSwitch), b38m::ignition::Ground) << "engine " << engine;
    flight.set(starter, 1);
    flight.run(2000);
    flight.set(starter, 0);
    flight.set(combustion, 1);
    flight.set(n2, 60);
    flight.set(startSwitch, b38m::ignition::Off);
    flight.run(1000);
}

/** The first officer's engine start: the captain presses the primary button, the aircraft starts the engine */
void orderEngineStart(Flight& flight, const std::string& label, int engine) {
    ASSERT_EQ(flight.nextAction(), label);
    flight.press();
    flight.run(4000);  // the gestures of the first officer
    runEngineStart(flight, engine);
}

/** The takeoff briefing done and the before start checklist and flow performed, the aircraft cold on the ramp */
void readyForEngineStart(Flight& flight, const std::string& startSequence = "") {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::BeaconLight, 0);
    flight.set(var::LeftPack, b38m::pack::Auto);
    flight.set(var::RightPack, b38m::pack::Auto);
    domain::BriefingValues values{{"runway", "27L"}, {"flaps", "5"}, {"packs", "OFF"}};
    if (!startSequence.empty()) {
        values["startSequence"] = startSequence;
    }
    flight.brief(domain::BriefingKind::Takeoff, values);
    for (int i = 0; i < 4000 && flight.phase() == FlightPhase::Preflight; ++i) {
        if (!flight.crew().preflightAccelerated()) {
            flight.crew().togglePreflightAcceleration();
        }
        flight.run(1000);
    }
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeStart);
    flight.readChecklist();
    flight.set(var::BeaconLight, 1);
    flight.settle();
    flight.set(var::LeftPack, b38m::pack::Auto);
    flight.set(var::RightPack, b38m::pack::Auto);
    flight.set(var::EngineStartSwitch1, b38m::ignition::Off);
    flight.set(var::EngineStartSwitch2, b38m::ignition::Off);
}

/** Feeds a value of one axis to a started flight control check and returns the phrases said by the update */
std::vector<std::string> controlCheckSays(b38m::FlightControlCheck& check, Flight& flight, domain::VariableSnapshot& aircraft,
                                          std::string_view axis, double value) {
    aircraft.set(axis, value);
    std::vector<std::string> phrases;
    for (const auto& utterance : check.update({0, aircraft, flight.crew().state()}).speech) {
        phrases.push_back(utterance.phrase);
    }
    return phrases;
}

}  // namespace

TEST(B38mFlight, FlightControlCheckCallsTheRudderFromSeventyPercentAndNeutralBelowTenPercent) {
    Flight flight;
    domain::VariableSnapshot aircraft;
    b38m::FlightControlCheck check;
    check.start();
    using Phrases = std::vector<std::string>;
    EXPECT_EQ(controlCheckSays(check, flight, aircraft, var::RudderPedal, 0.6), Phrases{});
    EXPECT_EQ(controlCheckSays(check, flight, aircraft, var::RudderPedal, 0.72), Phrases{"fullRight"});
    EXPECT_EQ(controlCheckSays(check, flight, aircraft, var::RudderPedal, -0.6), Phrases{});
    EXPECT_EQ(controlCheckSays(check, flight, aircraft, var::RudderPedal, -0.72), Phrases{"fullLeft"});
    EXPECT_EQ(controlCheckSays(check, flight, aircraft, var::RudderPedal, 0.12), Phrases{});
    EXPECT_EQ(controlCheckSays(check, flight, aircraft, var::RudderPedal, 0.08), Phrases{"neutral"});
}

TEST(B38mFlight, FlightControlCheckKeepsTheYokeThresholds) {
    Flight flight;
    domain::VariableSnapshot aircraft;
    b38m::FlightControlCheck check;
    check.start();
    using Phrases = std::vector<std::string>;
    for (const auto axis : {var::YokeX, var::YokeY}) {
        const bool pitch = axis == var::YokeY;
        EXPECT_EQ(controlCheckSays(check, flight, aircraft, axis, 0.72), Phrases{});
        EXPECT_EQ(controlCheckSays(check, flight, aircraft, axis, 0.9), Phrases{pitch ? "fullAft" : "fullRight"});
        EXPECT_EQ(controlCheckSays(check, flight, aircraft, axis, -0.72), Phrases{});
        EXPECT_EQ(controlCheckSays(check, flight, aircraft, axis, -0.9), Phrases{pitch ? "fullForward" : "fullLeft"});
        EXPECT_EQ(controlCheckSays(check, flight, aircraft, axis, 0.08), Phrases{});
        EXPECT_EQ(controlCheckSays(check, flight, aircraft, axis, 0.04), Phrases{"neutral"});
    }
}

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
    flight.set(var::FuelCenterQuantity, 400);
    flight.set(var::Course1, 270);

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
                                                 {"packs", "OFF"},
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
    EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::Xpndr);  // the TCAS is left off
    // overhead panel: yaw damper, signs, air conditioning panel
    EXPECT_EQ(flight.value(var::YawDamper), 0.0);
    EXPECT_EQ(flight.value(var::NoSmoking), b38m::passengerSign::Auto);
    EXPECT_EQ(flight.value(var::FastenBelts), b38m::passengerSign::Off);
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Auto);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Auto);
    EXPECT_EQ(flight.value(var::RecircFan2), 0.0);
    EXPECT_EQ(flight.value(var::IsolationValve), b38m::isolationValve::Auto);
    EXPECT_EQ(flight.value(var::EngineBleed1), 0.0);
    EXPECT_EQ(flight.value(var::ApuBleed), 0.0);
    // forward panel: the course of the captain, flight directors, VOR pointers, minimums; weather radar at TEST (OFF)
    EXPECT_EQ(flight.value(var::Course2), 270.0);
    EXPECT_EQ(flight.value(var::FlightDirector2), 1.0);
    EXPECT_EQ(flight.value(var::FlightDirector1), 1.0);
    EXPECT_EQ(flight.value(var::VorAdf1FirstOfficer), b38m::vorAdf::Vor);
    EXPECT_EQ(flight.value(var::VorAdf2FirstOfficer), b38m::vorAdf::Vor);
    EXPECT_EQ(flight.value(var::EfisMinimumsReset2), 0.0);
    EXPECT_GE(flight.eventTime(var::EfisMinimumsReset2, 1.0), 0);
    // the radar switch has two stable positions: set to TEST once, never held then released to NORM
    EXPECT_EQ(flight.value(var::WeatherRadarTest), b38m::weatherRadar::Test);
    EXPECT_GE(flight.eventTime(var::WeatherRadarTest, b38m::weatherRadar::Test), 0);
    EXPECT_EQ(flight.eventTime(var::WeatherRadarTest, b38m::weatherRadar::Norm), -1);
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

    // before start flow with the beacon on: transponder ON with the altitude reporting, no TCAS (VATSIM policy by default)
    flight.set(var::BeaconLight, 1);
    flight.settle();
    EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::On);
    EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::Xpndr);
    EXPECT_EQ(flight.value(var::HydElectric1Pump), 0.0);
    EXPECT_EQ(flight.value(var::HydElectric2Pump), 0.0);
    // fuel pumps: the center tank holds 400 gallons
    for (const auto pump : {var::FuelPumpForward1, var::FuelPumpAft1, var::FuelPumpForward2, var::FuelPumpAft2,
                            var::FuelPumpCenterLeft, var::FuelPumpCenterRight}) {
        EXPECT_EQ(flight.value(pump), 0.0) << pump;
    }

    // engine start led by the first officer, in the briefed order (2 then 1 by default): the packs go OFF for the first
    // engine only
    flight.set(var::EngineStartSwitch1, b38m::ignition::Off);
    flight.set(var::EngineStartSwitch2, b38m::ignition::Off);
    orderEngineStart(flight, "Start engine 2", 2);
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Off);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Off);
    orderEngineStart(flight, "Start engine 1", 1);
    flight.run(500);
    EXPECT_TRUE(flight.said("PF:startEngineTwo"));
    EXPECT_TRUE(flight.said("PF:startEngineOne"));
    EXPECT_TRUE(flight.said("PM:starterCutout"));
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Off, 1), -1);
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
    // generators pulsed to ON then back to neutral, APU bleed off before the APU switch, recall
    EXPECT_GE(flight.eventTime(var::Generator1, b38m::generator::On), 0);
    EXPECT_GE(flight.eventTime(var::Generator2, b38m::generator::On), flight.eventTime(var::Generator1, b38m::generator::On));
    EXPECT_EQ(flight.value(var::Generator1), b38m::generator::Neutral);
    EXPECT_EQ(flight.value(var::Generator2), b38m::generator::Neutral);
    EXPECT_EQ(flight.value(var::ApuBleed), 1.0);
    EXPECT_GE(flight.eventTime(var::ApuBleed, 1.0), 0);
    EXPECT_EQ(flight.value(var::Recall2), 0.0);
    EXPECT_GE(flight.eventTime(var::Recall2, 1.0), 0);
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Auto);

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

    // "Clear on the left": the first officer answers "Clear on the right" and switches the taxi lights on
    EXPECT_EQ(flight.nextAction(), "Clear on the left");
    flight.press();
    EXPECT_TRUE(flight.said("PF:clearLeft"));
    flight.settle();
    EXPECT_TRUE(flight.said("PM:clearRight"));
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 0.0);
    EXPECT_EQ(flight.value(var::TaxiLight), 0.0);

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
    // the TCAS goes to TA/RA at the line-up, the transponder stays ON
    EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::On);
    EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::TaRa);
    // the runway turnoff lights are switched on by the line-up flow (0 = ON), the landing lights wait for the takeoff
    // announcement
    EXPECT_NE(flight.value(var::LandingLightLeft), 0.0);
    EXPECT_NE(flight.value(var::LandingLightRight), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 0.0);
    // weather radar ON (NORM) after the lights
    EXPECT_EQ(flight.value(var::WeatherRadarTest), b38m::weatherRadar::Norm);
    EXPECT_GT(flight.eventTime(var::WeatherRadarTest, b38m::weatherRadar::Norm),
              flight.eventTime(var::RunwayTurnoffRight, 0.0));
    // packs OFF as briefed (left, then right), autothrottle armed, LNAV pressed and released
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Off);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Off);
    EXPECT_EQ(flight.value(var::Autothrottle), 1.0);
    EXPECT_GE(flight.eventTime(var::Lnav, 1.0), 0);
    EXPECT_EQ(flight.value(var::Lnav), 0.0);
    // the chime: ATTEND pushed, held at least half a second, released, before the announcement to the cabin; the fasten
    // belts sign is not cycled any more
    const auto attendPushed = flight.eventTime(var::PassengerAttend, b38m::test::Pushed);
    const auto attendReleased = flight.eventTime(var::PassengerAttend, b38m::test::Released);
    EXPECT_GE(attendPushed, 0);
    EXPECT_GE(attendReleased, attendPushed + 500);
    EXPECT_GT(flight.speechTime("PM:paSeatsForTakeoff"), attendReleased);
    EXPECT_EQ(flight.value(var::PassengerAttend), b38m::test::Released);
    EXPECT_EQ(flight.eventTime(var::FastenBelts, b38m::passengerSign::Off, 1), -1);
    EXPECT_EQ(flight.value(var::FastenBelts), b38m::passengerSign::On);
    EXPECT_EQ(flight.nextAction(), "Takeoff");
    flight.press();
    EXPECT_EQ(flight.phase(), FlightPhase::Takeoff);
    flight.run(5000);
    EXPECT_EQ(flight.value(var::LandingLightLeft), 0.0);
    EXPECT_EQ(flight.value(var::LandingLightRight), 0.0);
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
    for (const auto* phrase : {"PM:thrustSet", "PM:eightyKnots", "PM:check", "PF:check", "PM:v1", "PM:rotate", "PM:positiveRate"}) {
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
    // engine anti-ice was briefed: the continuous ignition stays
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Continuous);
    EXPECT_EQ(flight.eventTime(var::EngineStartSwitch1, b38m::ignition::Off), -1);
    // packs back to AUTO after the gear up lights: left, one second, right, "packs on"
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Auto);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Auto);
    // (the AUTO of each pack before are the preflight and the before taxi flow)
    EXPECT_GE(flight.eventTime(var::RightPack, b38m::pack::Auto, 2), flight.eventTime(var::LeftPack, b38m::pack::Auto, 2) + 900);
    EXPECT_TRUE(flight.said("PM:packsOn"));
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
    // the center tank is empty: the center pumps are switched off, the wing pumps stay on
    flight.set(var::FuelCenterQuantity, 5);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumpCenterLeft), 1.0);
    EXPECT_EQ(flight.value(var::FuelPumpCenterRight), 1.0);
    EXPECT_EQ(flight.value(var::FuelPumpForward1), 0.0);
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
    EXPECT_EQ(flight.value(var::FastenBelts), b38m::passengerSign::On);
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
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Continuous);
    EXPECT_EQ(flight.value(var::EngineStartSwitch2), b38m::ignition::Continuous);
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
    // the TCAS back to standby (XPNDR), the transponder stays ON with the VATSIM policy
    EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::Xpndr);
    EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::On);
    // the cabin crew, once each and in the order of the flight
    {
        const std::vector<std::string> cabin = {
            "FA:attendantCabinReady",   "PF:boardingApproved",     "PA:attendantDoorsArm",    "PA:attendantSafetyDemo",
            "FA:attendantCabinSecure",  "PM:cabinSecure",          "PA:attendantSeatbeltAdvice",
            "PA:attendantServiceStart", "PA:attendantDescent",     "PM:foLandingTwoMinutes",  "PA:attendantArrivalWelcome"};
        int previous = -1;
        for (const auto& phrase : cabin) {
            const int index = flight.speechIndex(phrase);
            EXPECT_GT(index, previous) << phrase;
            previous = index;
            EXPECT_EQ(std::count(flight.spoken().begin(), flight.spoken().end(), phrase), 1) << phrase;
        }
        EXPECT_FALSE(flight.said("PA:attendantDimLights"));  // daylight at the engine start
    }
    EXPECT_EQ(flight.value(var::PositionLight), b38m::positionLight::Steady);
    EXPECT_EQ(flight.value(var::Autobrake), b38m::autobrake::Off);
    // landing lights off, weather radar to TEST (OFF), ignition OFF
    EXPECT_EQ(flight.value(var::LandingLightLeft), 1.0);
    EXPECT_EQ(flight.value(var::LandingLightRight), 1.0);
    EXPECT_EQ(flight.value(var::WeatherRadarTest), b38m::weatherRadar::Test);
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Off);
    EXPECT_EQ(flight.value(var::EngineStartSwitch2), b38m::ignition::Off);
    // the APU was started (held at START) and the switch is back to ON
    EXPECT_EQ(flight.value(var::ApuSwitch), b38m::apu::On);
    EXPECT_EQ(flight.value(var::WingLight), 1.0);
    // flight directors (first officer, then captain), autothrottle and the four pointers off
    EXPECT_EQ(flight.value(var::FlightDirector1), 0.0);
    EXPECT_EQ(flight.value(var::FlightDirector2), 0.0);
    EXPECT_LT(flight.eventTime(var::FlightDirector2, 0.0), flight.eventTime(var::FlightDirector1, 0.0));
    EXPECT_EQ(flight.value(var::Autothrottle), 0.0);
    for (const auto pointer : {var::VorAdf1Captain, var::VorAdf2Captain, var::VorAdf1FirstOfficer, var::VorAdf2FirstOfficer}) {
        EXPECT_EQ(flight.value(pointer), b38m::vorAdf::Off) << pointer;
    }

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
    // engines still running: the APU supplies the aircraft
    flight.run(20000);
    EXPECT_GE(flight.eventTime(var::ApuGenerator1, b38m::generator::On), 0);
    EXPECT_GE(flight.eventTime(var::ApuGenerator2, b38m::generator::On), 0);
    EXPECT_EQ(flight.value(var::ApuBleed), 0.0);
    EXPECT_EQ(flight.value(var::EngineBleed1), 1.0);
    EXPECT_EQ(flight.value(var::EngineBleed2), 1.0);
    flight.set(var::IrsLeft, b38m::irs::Nav);
    flight.set(var::IrsRight, b38m::irs::Nav);
    flight.set(var::Engine1Combustion, 0);
    flight.set(var::Engine2Combustion, 0);
    flight.settle();
    EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::Standby);  // VATSIM policy: STBY at the parking
    EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::Xpndr);
    EXPECT_EQ(flight.value(var::HydElectric1Pump), 1.0);
    EXPECT_EQ(flight.value(var::FuelPumpForward1), 1.0);
    EXPECT_EQ(flight.value(var::FuelPumpAft2), 1.0);
    EXPECT_EQ(flight.value(var::FastenBelts), b38m::passengerSign::Off);
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Auto);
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
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Off);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Off);
    // (after the engine start and the line-up)
    EXPECT_LT(flight.eventTime(var::LeftPack, b38m::pack::Off, 2), flight.eventTime(var::RightPack, b38m::pack::Off, 2));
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

namespace {

/** Runs the preflight (accelerated) until the before start phase */
void runPreflight(Flight& flight) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    for (int i = 0; i < 4000 && flight.phase() == FlightPhase::Preflight; ++i) {
        if (!flight.crew().preflightAccelerated()) {
            flight.crew().togglePreflightAcceleration();
        }
        flight.run(1000);
    }
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeStart);
}

}  // namespace

TEST(B38mFlight, PreflightLeavesWhatIsAlreadySetAlone) {
    Flight flight;
    flight.set(var::YawDamper, 0);
    flight.set(var::NoSmoking, b38m::passengerSign::Auto);
    flight.set(var::FastenBelts, b38m::passengerSign::Off);
    for (const auto sw : {var::RecircFan1, var::RecircFan2, var::EngineBleed1, var::EngineBleed2, var::ApuBleed}) {
        flight.set(sw, 0);
    }
    flight.set(var::LeftPack, b38m::pack::Auto);
    flight.set(var::RightPack, b38m::pack::Auto);
    flight.set(var::IsolationValve, b38m::isolationValve::Auto);
    flight.set(var::Course1, 90);
    flight.set(var::Course2, 90);
    flight.set(var::FlightDirector1, 1);
    flight.set(var::FlightDirector2, 1);
    flight.set(var::VorAdf1FirstOfficer, b38m::vorAdf::Vor);
    flight.set(var::VorAdf2FirstOfficer, b38m::vorAdf::Vor);
    runPreflight(flight);
    for (const auto name : {var::YawDamper, var::NoSmoking, var::FastenBelts, var::RecircFan1, var::LeftPack,
                            var::RightPack, var::IsolationValve, var::EngineBleed1, var::ApuBleed, var::Course2,
                            var::FlightDirector1, var::FlightDirector2, var::VorAdf1FirstOfficer}) {
        EXPECT_EQ(flight.eventTime(name, flight.value(name)), -1) << name;
    }
}

TEST(B38mFlight, FirstOfficerFlightDirectorComesBeforeTheCaptainsAfterAPause) {
    Flight flight;
    flight.set(var::FlightDirector1, 0);
    flight.set(var::FlightDirector2, 0);
    flight.set(var::Course1, 123);
    runPreflight(flight);
    const auto first = flight.eventTime(var::FlightDirector2, 1.0);
    const auto second = flight.eventTime(var::FlightDirector1, 1.0);
    EXPECT_GE(first, 0);
    EXPECT_GE(second, first + 1500);
    EXPECT_EQ(flight.value(var::Course2), 123.0);
}

TEST(B38mFlight, FlightDirectorOfTheCaptainAloneWhenTheFirstOfficersIsOn) {
    Flight flight;
    flight.set(var::FlightDirector2, 1);
    flight.set(var::FlightDirector1, 0);
    runPreflight(flight);
    EXPECT_EQ(flight.eventTime(var::FlightDirector2, 1.0), -1);
    EXPECT_GE(flight.eventTime(var::FlightDirector1, 1.0), 0);
}

TEST(B38mFlight, NightPreflightTurnsOnTheLogoAndWalkaroundLightsBeforeTheExteriorInspection) {
    Flight flight;
    flight.set(var::TimeOfDay, 3);
    for (const auto light : {var::LogoLight, var::WingLight, var::WheelWellLight}) {
        flight.set(light, 1);
    }
    runPreflight(flight);
    for (const auto light : {var::LogoLight, var::WingLight, var::WheelWellLight}) {
        const auto at = flight.eventTime(light, 0.0);
        EXPECT_GE(at, 0) << light;
        EXPECT_LT(at, flight.speechTime("PM:walkaroundGoingOut")) << light;
    }
}

TEST(B38mFlight, DayPreflightLeavesTheLogoAndWalkaroundLightsOff) {
    Flight flight;
    flight.set(var::TimeOfDay, 1);
    for (const auto light : {var::LogoLight, var::WingLight, var::WheelWellLight}) {
        flight.set(light, 1);
    }
    runPreflight(flight);
    for (const auto light : {var::LogoLight, var::WingLight, var::WheelWellLight}) {
        EXPECT_EQ(flight.value(light), 1.0) << light;
    }
}

namespace {

/** Before start with the beacon on, the checklist read and the flow done */
void beforeStartFlow(Flight& flight, double centerGallons) {
    stepToPhase(flight, FlightPhase::BeforeStart);
    flight.set(var::FuelCenterQuantity, centerGallons);
    flight.readChecklist();
    flight.set(var::BeaconLight, 1);
    flight.settle();
}

const std::initializer_list<std::string_view> WING_PUMPS = {var::FuelPumpForward1, var::FuelPumpAft1,
                                                            var::FuelPumpForward2, var::FuelPumpAft2};

}  // namespace

TEST(B38mFlight, BeforeStartTurnsOnAllTheFuelPumpsWhenTheCenterTankHoldsFuel) {
    Flight flight;
    beforeStartFlow(flight, 400);
    for (const auto pump : WING_PUMPS) {
        EXPECT_EQ(flight.value(pump), 0.0) << pump;
    }
    EXPECT_EQ(flight.value(var::FuelPumpCenterLeft), 0.0);
    EXPECT_EQ(flight.value(var::FuelPumpCenterRight), 0.0);
    // the center pumps first
    EXPECT_LT(flight.eventTime(var::FuelPumpCenterLeft, 0.0), flight.eventTime(var::FuelPumpForward1, 0.0));
}

TEST(B38mFlight, BeforeStartLeavesTheCenterPumpsOffWithoutCenterFuel) {
    Flight flight;
    flight.set(var::FuelPumpCenterLeft, 1);
    flight.set(var::FuelPumpCenterRight, 1);
    beforeStartFlow(flight, 100);
    for (const auto pump : WING_PUMPS) {
        EXPECT_EQ(flight.value(pump), 0.0) << pump;
    }
    EXPECT_EQ(flight.value(var::FuelPumpCenterLeft), 1.0);
    EXPECT_EQ(flight.value(var::FuelPumpCenterRight), 1.0);
}

TEST(B38mFlight, CenterPumpsGoOffInFlightWhenTheCenterTankIsEmpty) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Climb);
    flight.set(var::OnGround, 0);
    flight.set(var::FuelPumpCenterLeft, 0);
    flight.set(var::FuelPumpCenterRight, 0);
    flight.set(var::FuelPumpForward1, 0);
    flight.set(var::FuelCenterQuantity, 300);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumpCenterLeft), 0.0);
    flight.set(var::FuelCenterQuantity, 3);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumpCenterLeft), 1.0);
    EXPECT_EQ(flight.value(var::FuelPumpCenterRight), 1.0);
    EXPECT_EQ(flight.value(var::FuelPumpForward1), 0.0);
}

TEST(B38mFlight, CenterPumpsAreNotSwitchedOffOnTheGround) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Taxi);
    flight.set(var::FuelPumpCenterLeft, 0);
    flight.set(var::FuelPumpCenterRight, 0);
    flight.set(var::FuelCenterQuantity, 3);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumpCenterLeft), 0.0);
}

TEST(B38mFlight, TheBeforeTaxiFlowSwitchesTheAntiIceOffWhenItIsBriefedOffOrNotBriefed) {
    Flight flight;
    readyForEngineStart(flight);  // briefed without anti-ice: OFF
    // the switches are on (0 is on in the 737) when the engines are started
    for (const auto sw : {var::EngineAntiIce1, var::EngineAntiIce2, var::WingAntiIce}) {
        flight.set(sw, 0.0);
    }
    orderEngineStart(flight, "Start engine 2", 2);
    orderEngineStart(flight, "Start engine 1", 1);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);
    flight.settle();
    EXPECT_EQ(flight.value(var::EngineAntiIce1), 1.0);  // 1 is off
    EXPECT_EQ(flight.value(var::EngineAntiIce2), 1.0);
    EXPECT_EQ(flight.value(var::WingAntiIce), 1.0);
}

TEST(B38mFlight, AfterStartPulsesTheGeneratorsAndSwitchesTheApuBleedOffBeforeTheApu) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterStart);
    flight.set(var::ApuSwitch, b38m::apu::On);
    flight.set(var::ApuBleed, 0);
    flight.settle();
    const auto first = flight.eventTime(var::Generator1, b38m::generator::On);
    const auto neutral = flight.eventTime(var::Generator1, b38m::generator::Neutral);
    EXPECT_GE(first, 0);
    EXPECT_GT(neutral, first);
    EXPECT_GT(flight.eventTime(var::Generator2, b38m::generator::On), neutral);
    EXPECT_EQ(flight.value(var::Generator2), b38m::generator::Neutral);
    const auto bleed = flight.eventTime(var::ApuBleed, 1.0);
    EXPECT_GE(bleed, 0);
    EXPECT_GT(flight.eventTime(var::ApuSwitch, b38m::apu::Off), bleed);
}

namespace {

/** Line-up of a flight briefed with the packs for the takeoff, then the takeoff with the gear up */
void lineUpAndGearUp(Flight& flight, const char* packs, double initialPack) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, {{"runway", "27L"}, {"flaps", "5"}, {"packs", packs}});
    for (int i = 0; i < 20 && flight.phase() != FlightPhase::Taxi; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    flight.set(var::FlapsHandleIndex, b38m::flaps::Five);
    flight.set(var::LeftPack, initialPack);
    flight.set(var::RightPack, initialPack);
    flight.readChecklist();
    ASSERT_EQ(flight.nextAction(), "Line-up");
    flight.press();
    flight.settle();
    flight.press();  // takeoff
    flight.set(var::Throttle1, 95);
    flight.set(var::Throttle2, 95);
    flight.set(var::IndicatedAirspeed, 150);
    flight.set(var::GroundSpeed, 150);
    flight.run(500);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 1);
    flight.set(var::VerticalSpeed, 2000);
    flight.set(var::RadioAltitude, 100);
    flight.run(500);
    flight.set(var::GearHandleDown, 0);
    flight.settle();
}

}  // namespace

TEST(B38mFlight, PacksOffForTakeoffAreSetAtTheLineUpAndBackToAutoAfterTheGearUp) {
    Flight flight;
    lineUpAndGearUp(flight, "OFF", b38m::pack::Auto);
    const auto leftOff = flight.eventTime(var::LeftPack, b38m::pack::Off);
    const auto rightOff = flight.eventTime(var::RightPack, b38m::pack::Off);
    EXPECT_GE(leftOff, 0);
    EXPECT_GT(rightOff, leftOff);
    const auto leftAuto = flight.eventTime(var::LeftPack, b38m::pack::Auto);
    const auto rightAuto = flight.eventTime(var::RightPack, b38m::pack::Auto);
    EXPECT_GT(leftAuto, rightOff);
    EXPECT_GE(rightAuto, leftAuto + 900);
    EXPECT_EQ(flight.speechTime("PM:packsOn") >= rightAuto, true);
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Auto);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Auto);
}

TEST(B38mFlight, PacksOnForTakeoffAreNotTouched) {
    Flight flight;
    lineUpAndGearUp(flight, "ON", b38m::pack::Auto);
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Off), -1);
    EXPECT_EQ(flight.eventTime(var::RightPack, b38m::pack::Off), -1);
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Auto), -1);
    EXPECT_FALSE(flight.said("PM:packsOn"));
}

TEST(B38mFlight, DescentThroughTenThousandTurnsTheBeltsOnBeforeTheAnnouncement) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Descent);
    flight.set(var::OnGround, 0);
    flight.set(var::FastenBelts, b38m::passengerSign::Off);
    flight.set(var::IndicatedAltitude, 9000);
    flight.set(var::RadioAltitude, 8000);
    flight.set(var::VerticalSpeed, -2000);
    flight.settle();
    const auto belts = flight.eventTime(var::FastenBelts, b38m::passengerSign::On);
    EXPECT_GE(belts, 0);
    EXPECT_GT(flight.speechTime("PM:paSeatsForLanding"), belts);
}

TEST(B38mFlight, DescentLeavesTheBeltsAloneWhenTheyAreOn) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Descent);
    flight.set(var::OnGround, 0);
    flight.set(var::FastenBelts, b38m::passengerSign::On);
    flight.set(var::IndicatedAltitude, 9000);
    flight.set(var::RadioAltitude, 8000);
    flight.set(var::VerticalSpeed, -2000);
    flight.settle();
    EXPECT_EQ(flight.eventTime(var::FastenBelts, b38m::passengerSign::On), -1);
}

TEST(B38mFlight, ParkingWithTheEnginesRunningStartsTheApuFlowOnceTheApuIsOn) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Parking);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::EngineBleed1, 0);
    flight.set(var::EngineBleed2, 0);
    flight.set(var::ApuBleed, 1);
    flight.set(var::ApuSwitch, b38m::apu::Off);
    flight.settle();
    // the APU is not running: the flow waits
    EXPECT_EQ(flight.eventTime(var::ApuGenerator1, b38m::generator::On), -1);
    flight.set(var::ApuSwitch, b38m::apu::On);
    flight.settle();
    EXPECT_GE(flight.eventTime(var::ApuGenerator1, b38m::generator::On), 0);
    EXPECT_GE(flight.eventTime(var::ApuGenerator2, b38m::generator::On), 0);
    EXPECT_EQ(flight.value(var::ApuGenerator1), b38m::generator::Neutral);
    EXPECT_EQ(flight.value(var::ApuBleed), 0.0);
    EXPECT_EQ(flight.value(var::EngineBleed1), 1.0);
    EXPECT_EQ(flight.value(var::EngineBleed2), 1.0);
}

TEST(B38mFlight, ParkingFlowWaitsForTheTaxiLightsWhenTheyWereRequested) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::ApuSwitch, b38m::apu::On);
    flight.settle();
    ASSERT_EQ(flight.nextAction(), "Taxi lights off");
    flight.press();
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::Parking);
    // the taxi lights flow is running: the APU flow has not started
    EXPECT_EQ(flight.eventTime(var::ApuGenerator1, b38m::generator::On), -1);
    flight.settle();
    EXPECT_GE(flight.eventTime(var::ApuGenerator1, b38m::generator::On), 0);
}

TEST(B38mFlight, AfterLandingSwitchesFlightDirectorsAutothrottleAndPointersOff) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.set(var::FlightDirector1, 1);
    flight.set(var::FlightDirector2, 1);
    flight.set(var::Autothrottle, 1);
    for (const auto pointer : {var::VorAdf1Captain, var::VorAdf2Captain, var::VorAdf1FirstOfficer, var::VorAdf2FirstOfficer}) {
        flight.set(pointer, b38m::vorAdf::Vor);
    }
    flight.settle();
    EXPECT_EQ(flight.value(var::FlightDirector1), 0.0);
    EXPECT_EQ(flight.value(var::FlightDirector2), 0.0);
    EXPECT_LT(flight.eventTime(var::FlightDirector2, 0.0), flight.eventTime(var::FlightDirector1, 0.0));
    EXPECT_EQ(flight.value(var::Autothrottle), 0.0);
    for (const auto pointer : {var::VorAdf1Captain, var::VorAdf2Captain, var::VorAdf1FirstOfficer, var::VorAdf2FirstOfficer}) {
        EXPECT_EQ(flight.value(pointer), b38m::vorAdf::Off) << pointer;
    }
}

TEST(B38mFlight, ShutdownSwitchesThePumpsAndTheBeltsOffAndRestoresTheBleedAndPacks) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Parking);
    for (const auto pump : {var::FuelPumpForward1, var::FuelPumpAft1, var::FuelPumpForward2, var::FuelPumpAft2,
                            var::FuelPumpCenterLeft, var::FuelPumpCenterRight}) {
        flight.set(pump, 0);
    }
    flight.set(var::FastenBelts, b38m::passengerSign::On);
    flight.set(var::ApuBleed, 1);
    flight.set(var::LeftPack, b38m::pack::Off);
    flight.set(var::RightPack, b38m::pack::Off);
    flight.settle();
    for (const auto pump : {var::FuelPumpForward1, var::FuelPumpAft1, var::FuelPumpForward2, var::FuelPumpAft2,
                            var::FuelPumpCenterLeft, var::FuelPumpCenterRight}) {
        EXPECT_EQ(flight.value(pump), 1.0) << pump;
    }
    EXPECT_EQ(flight.value(var::FastenBelts), b38m::passengerSign::Off);
    EXPECT_EQ(flight.value(var::ApuBleed), 0.0);
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Auto);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Auto);
}

TEST(B38mFlight, SecureSwitchesThePacksOffLeftThenRight) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Securing);
    flight.set(var::LeftPack, b38m::pack::Auto);
    flight.set(var::RightPack, b38m::pack::Auto);
    flight.settle();
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Off);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Off);
    EXPECT_LT(flight.eventTime(var::LeftPack, b38m::pack::Off), flight.eventTime(var::RightPack, b38m::pack::Off));
}

namespace {

/** The switches read as unknown (never set): the OFF items must act all the same */
void allLightsUnknown(Flight& flight) {
    for (const auto light : {var::LandingLightLeft, var::LandingLightRight, var::RunwayTurnoffLeft,
                             var::RunwayTurnoffRight, var::TaxiLight, var::WheelWellLight, var::WingLight}) {
        flight.set(light, std::nan(""));
    }
}

}  // namespace

TEST(B38mFlight, GearUpLightsAreSwitchedOffWhenTheirReadingIsUnknown) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    allLightsUnknown(flight);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 0);
    flight.set(var::IndicatedAltitude, 800);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(10000);
    for (const auto light : {var::RunwayTurnoffLeft, var::RunwayTurnoffRight, var::TaxiLight, var::WheelWellLight}) {
        EXPECT_GE(flight.eventTime(light, LIGHT_OFF), 0) << light;
    }
}

TEST(B38mFlight, GearUpLightsAreSwitchedOffWhenOnlyOneSwitchOfAPairReadsOff) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    allLightsUnknown(flight);
    flight.set(var::RunwayTurnoffLeft, LIGHT_OFF);  // the other one is unknown
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 0);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(10000);
    EXPECT_GE(flight.eventTime(var::RunwayTurnoffRight, LIGHT_OFF), 0);
}

TEST(B38mFlight, LightsAreLeftAloneWhenTheirReadingConfirmsThemOff) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    for (const auto light : {var::LandingLightLeft, var::LandingLightRight, var::RunwayTurnoffLeft,
                             var::RunwayTurnoffRight, var::TaxiLight, var::WheelWellLight, var::WingLight}) {
        flight.set(light, LIGHT_OFF);
    }
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 0);
    flight.set(var::IndicatedAltitude, 10500);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(10000);
    for (const auto light : {var::LandingLightLeft, var::RunwayTurnoffLeft, var::TaxiLight, var::WheelWellLight,
                             var::WingLight}) {
        EXPECT_EQ(flight.eventTime(light, LIGHT_OFF), -1) << light;
    }
}

TEST(B38mFlight, LandingAndWingLightsAreSwitchedOffAboveTenThousandWhenTheirReadingIsUnknown) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    allLightsUnknown(flight);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 0);
    flight.set(var::IndicatedAltitude, 10500);
    flight.set(var::VerticalSpeed, 2000);
    flight.settle();
    EXPECT_GE(flight.eventTime(var::LandingLightLeft, LIGHT_OFF), 0);
    EXPECT_GE(flight.eventTime(var::LandingLightRight, LIGHT_OFF), 0);
    EXPECT_GE(flight.eventTime(var::WingLight, LIGHT_OFF), 0);
}

TEST(B38mFlight, AfterLandingSwitchesTheLandingAndWingLightsOffWhenTheirReadingIsUnknown) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    allLightsUnknown(flight);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.settle();
    EXPECT_GE(flight.eventTime(var::LandingLightLeft, LIGHT_OFF), 0);
    EXPECT_GE(flight.eventTime(var::LandingLightRight, LIGHT_OFF), 0);
    EXPECT_GE(flight.eventTime(var::WingLight, LIGHT_OFF), 0);
}

TEST(B38mFlight, TaxiLightsOffAndShutdownSwitchTheLightsOffWhenTheirReadingIsUnknown) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    allLightsUnknown(flight);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.settle();
    ASSERT_EQ(flight.nextAction(), "Taxi lights off");
    flight.press();
    flight.settle();
    for (const auto light : {var::RunwayTurnoffLeft, var::RunwayTurnoffRight, var::TaxiLight}) {
        EXPECT_GE(flight.eventTime(light, LIGHT_OFF), 0) << light;
    }

    Flight shutdown;
    stepToPhase(shutdown, FlightPhase::Parking);
    allLightsUnknown(shutdown);
    shutdown.settle();
    for (const auto light : {var::RunwayTurnoffLeft, var::RunwayTurnoffRight, var::TaxiLight, var::WheelWellLight}) {
        EXPECT_GE(shutdown.eventTime(light, LIGHT_OFF), 0) << light;
    }
}

TEST(B38mFlight, PumpsAndBleedsAreSwitchedOffWhenTheirReadingIsUnknown) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Parking);
    flight.set(var::ApuSwitch, std::nan(""));
    flight.settle();
    for (const auto pump : {var::FuelPumpForward1, var::FuelPumpAft1, var::FuelPumpForward2, var::FuelPumpAft2,
                            var::FuelPumpCenterLeft, var::FuelPumpCenterRight, var::HydElectric1Pump,
                            var::HydElectric2Pump}) {
        EXPECT_GE(flight.eventTime(pump, 1.0), 0) << pump;
    }
}

TEST(B38mFlight, CenterPumpsAreSwitchedOffInFlightWhenTheirReadingIsUnknown) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Climb);
    flight.set(var::OnGround, 0);
    flight.set(var::FuelCenterQuantity, 3);
    flight.settle();
    EXPECT_GE(flight.eventTime(var::FuelPumpCenterLeft, 1.0), 0);
    EXPECT_GE(flight.eventTime(var::FuelPumpCenterRight, 1.0), 0);
}

TEST(B38mFlight, WeatherRadarIsSetToTestOnceInThePreflightAndToNormAtTheLineUp) {
    Flight flight;
    runPreflight(flight);
    EXPECT_EQ(flight.value(var::WeatherRadarTest), b38m::weatherRadar::Test);
    EXPECT_EQ(flight.eventTime(var::WeatherRadarTest, b38m::weatherRadar::Norm), -1);
}

TEST(B38mFlight, WeatherRadarAlreadyAtTestIsLeftAloneInThePreflight) {
    Flight flight;
    flight.set(var::WeatherRadarTest, b38m::weatherRadar::Test);
    runPreflight(flight);
    EXPECT_EQ(flight.eventTime(var::WeatherRadarTest, b38m::weatherRadar::Test), -1);
}

TEST(B38mFlight, WeatherRadarGoesToTestAfterLanding) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    flight.set(var::WeatherRadarTest, b38m::weatherRadar::Norm);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.settle();
    EXPECT_EQ(flight.value(var::WeatherRadarTest), b38m::weatherRadar::Test);
}

TEST(B38mFlight, LineUpSetsTheWeatherRadarToNormAfterTheRunwayTurnoffLights) {
    Flight flight;
    lineUpAndGearUp(flight, "ON", b38m::pack::Auto);
    EXPECT_EQ(flight.value(var::WeatherRadarTest), b38m::weatherRadar::Norm);
    EXPECT_GT(flight.eventTime(var::WeatherRadarTest, b38m::weatherRadar::Norm),
              flight.eventTime(var::RunwayTurnoffRight, LIGHT_ON));
}

TEST(B38mFlight, TheLandingLightsComeOnWithTheTakeoffAnnouncementAndNotAtTheLineUp) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, {{"runway", "27L"}, {"flaps", "5"}, {"packs", "ON"}});
    for (int i = 0; i < 20 && flight.phase() != FlightPhase::Taxi; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    flight.set(var::FlapsHandleIndex, b38m::flaps::Five);
    flight.readChecklist();
    ASSERT_EQ(flight.nextAction(), "Line-up");
    flight.press();
    flight.settle();
    // the line-up flow is done (runway turnoff lights on) and the landing lights are still off
    EXPECT_GE(flight.eventTime(var::RunwayTurnoffRight, LIGHT_ON), 0);
    EXPECT_NE(flight.value(var::LandingLightLeft), LIGHT_ON);
    EXPECT_NE(flight.value(var::LandingLightRight), LIGHT_ON);
    EXPECT_LT(flight.eventTime(var::LandingLightLeft, LIGHT_ON), 0);
    flight.run(30000);
    EXPECT_NE(flight.value(var::LandingLightLeft), LIGHT_ON);

    flight.press();  // "Takeoff"
    flight.settle();
    EXPECT_EQ(flight.value(var::LandingLightLeft), LIGHT_ON);
    EXPECT_EQ(flight.value(var::LandingLightRight), LIGHT_ON);
    EXPECT_GT(flight.eventTime(var::LandingLightLeft, LIGHT_ON), flight.eventTime(var::RunwayTurnoffRight, LIGHT_ON));
}

TEST(B38mFlight, AfterLandingTheTcasGoesToXpndrAndTheTransponderToStandbyOnlyWithTheIvaoPolicy) {
    for (const bool ivao : {false, true}) {
        Flight flight;
        flight.set(var::SsrPolicy, ivao ? 1 : 0);
        stepToPhase(flight, FlightPhase::AfterLanding);
        flight.set(var::XpdrMode, b38m::xpdr::On);
        flight.set(var::XpdrOperatingMode, b38m::xpdr::TaRa);
        flight.set(var::ParkingBrake, 0);
        flight.set(var::GroundSpeed, 15);
        flight.settle();
        EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::Xpndr) << (ivao ? "IVAO" : "VATSIM");
        EXPECT_EQ(flight.value(var::XpdrMode), ivao ? b38m::xpdr::Standby : b38m::xpdr::On);
    }
}

TEST(B38mFlight, TheTcasGoesToTaRaAndTheTransponderOnAtTheLineUpWithBothPolicies) {
    for (const bool ivao : {false, true}) {
        Flight flight;
        flight.set(var::SsrPolicy, ivao ? 1 : 0);
        // as left by the before start flow: ON with VATSIM, STBY with IVAO, the TCAS off
        flight.set(var::XpdrMode, ivao ? b38m::xpdr::Standby : b38m::xpdr::On);
        flight.set(var::XpdrOperatingMode, b38m::xpdr::Xpndr);
        ASSERT_TRUE(flight.crew().startFlight(0));
        flight.brief(domain::BriefingKind::Takeoff, {{"runway", "27L"}, {"flaps", "5"}});
        for (int i = 0; i < 20 && flight.phase() != FlightPhase::Taxi; ++i) {
            ASSERT_TRUE(flight.step(1));
        }
        flight.set(var::FlapsHandleIndex, b38m::flaps::Five);
        flight.readChecklist();
        ASSERT_EQ(flight.nextAction(), "Line-up");
        flight.press();
        flight.settle();
        EXPECT_EQ(flight.value(var::XpdrMode), b38m::xpdr::On);
        EXPECT_EQ(flight.value(var::XpdrOperatingMode), b38m::xpdr::TaRa);
    }
}

namespace {

/** After takeoff with the flaps up and the takeoff briefed with the anti-ice given; the start switches at CONT */
void flapsUpAfterTakeoff(Flight& flight, const char* antiIce) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff,
                 {{"runway", "27L"}, {"flaps", "5"}, {"packs", "ON"}, {"antiIce", antiIce}});
    for (int i = 0; i < 20 && flight.phase() != FlightPhase::Taxi; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    flight.set(var::FlapsHandleIndex, b38m::flaps::Five);
    flight.set(var::EngineStartSwitch1, b38m::ignition::Continuous);
    flight.set(var::EngineStartSwitch2, b38m::ignition::Continuous);
    const bool antiIceOn = std::string_view(antiIce) != "off";
    for (const auto sw : {var::EngineAntiIce1, var::EngineAntiIce2}) {
        flight.set(sw, antiIceOn ? 0.0 : 1.0);
    }
    flight.set(var::WingAntiIce, 1.0);
    flight.readChecklist();
    flight.press();  // line-up
    flight.settle();
    flight.press();  // takeoff
    flight.set(var::Throttle1, 95);
    flight.set(var::Throttle2, 95);
    flight.set(var::IndicatedAirspeed, 150);
    flight.set(var::GroundSpeed, 150);
    flight.run(500);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 1);
    flight.set(var::VerticalSpeed, 2000);
    flight.set(var::RadioAltitude, 100);
    flight.run(500);
    flight.press();  // gear up
    flight.set(var::RadioAltitude, 1500);
    flight.run(500);
    for (int i = 0; i < 3 && flight.nextAction().starts_with("Flaps"); ++i) {
        flight.press();
    }
    ASSERT_EQ(flight.value(var::FlapsHandleIndex), 0.0);
    flight.settle();
    ASSERT_EQ(flight.phase(), FlightPhase::AfterTakeoff);
}

}  // namespace

TEST(B38mFlight, AfterTakeoffSwitchesTheContinuousIgnitionOffWithoutEngineAntiIce) {
    Flight flight;
    flapsUpAfterTakeoff(flight, "off");
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Off);
    EXPECT_EQ(flight.value(var::EngineStartSwitch2), b38m::ignition::Off);
}

TEST(B38mFlight, AfterTakeoffKeepsTheContinuousIgnitionWithEngineAntiIce) {
    Flight flight;
    flapsUpAfterTakeoff(flight, "eng");
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Continuous);
    EXPECT_EQ(flight.eventTime(var::EngineStartSwitch1, b38m::ignition::Off), -1);
}

TEST(B38mFlight, GearDownOnTheApproachSetsTheContinuousIgnitionAndAGoAroundResetsTheFlow) {
    Flight flight;
    approachWithGear(flight, false);
    flight.set(var::EngineStartSwitch1, b38m::ignition::Off);
    flight.set(var::EngineStartSwitch2, b38m::ignition::Off);
    flight.run(5000);
    // the gear is up: the flow waits
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Off);
    flight.set(var::GearHandleDown, 1);
    flight.settle();
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Continuous);
    EXPECT_EQ(flight.value(var::EngineStartSwitch2), b38m::ignition::Continuous);
    EXPECT_TRUE(flight.crew().doneFlows().contains(b38m::flow::FinalApproach));

    // go-around: the flow is done again for the next approach
    flight.set(var::Throttle1, 95);
    flight.set(var::Throttle2, 95);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::GoAround);
    EXPECT_FALSE(flight.crew().doneFlows().contains(b38m::flow::FinalApproach));
}

TEST(B38mFlight, ParkingArrivalRunsWhenTheApuRunsWhateverTheReadingOfItsSwitch) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Parking);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::EngineBleed1, 0);
    flight.set(var::EngineBleed2, 0);
    flight.set(var::ApuSwitch, b38m::apu::Off);
    flight.set(var::ApuRpm, 0);
    flight.settle();
    // the APU does not run and its switch is OFF: the flow waits
    EXPECT_EQ(flight.eventTime(var::ApuGenerator1, b38m::generator::On), -1);
    // the APU runs but the reading of its switch is stale
    flight.set(var::ApuSwitch, std::nan(""));
    flight.set(var::ApuRpm, 100);
    flight.settle();
    EXPECT_GE(flight.eventTime(var::ApuGenerator1, b38m::generator::On), 0);
    EXPECT_EQ(flight.value(var::EngineBleed1), 1.0);
}

TEST(B38mFlight, ParkingArrivalRunsAfterTheAfterLandingFlowWhenTheApuSwitchIsNotConfirmedOff) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.settle();
    ASSERT_TRUE(flight.crew().doneFlows().contains(b38m::flow::AfterLanding));
    flight.set(var::ApuSwitch, std::nan(""));  // stale reading
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.settle();
    ASSERT_EQ(flight.phase(), FlightPhase::Parking);
    EXPECT_GE(flight.eventTime(var::ApuGenerator1, b38m::generator::On), 0);
    EXPECT_GE(flight.eventTime(var::ApuGenerator2, b38m::generator::On), 0);
}

TEST(B38mFlight, ParkingArrivalWithTheApuRunningWaitsForTheTaxiLightsWhenRequested) {
    Flight flight;
    stepToPhase(flight, FlightPhase::AfterLanding);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.settle();
    flight.set(var::ApuSwitch, std::nan(""));
    flight.set(var::ApuRpm, 100);
    ASSERT_EQ(flight.nextAction(), "Taxi lights off");
    flight.press();
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::Parking);
    EXPECT_EQ(flight.eventTime(var::ApuGenerator1, b38m::generator::On), -1);
    flight.settle();
    EXPECT_GE(flight.eventTime(var::ApuGenerator1, b38m::generator::On), 0);
}

TEST(B38mFlight, ParkingArrivalDoesNotRunWhenTheApuSwitchIsOffAndTheApuStopped) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Parking);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::ApuSwitch, b38m::apu::Off);
    flight.set(var::ApuRpm, 0);
    flight.settle();
    EXPECT_EQ(flight.eventTime(var::ApuGenerator1, b38m::generator::On), -1);
}

namespace {

/** Forces the phases forward until the one given, the flight being started already */
void stepOn(Flight& flight, FlightPhase phase) {
    for (int i = 0; i < 20 && flight.phase() != phase; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    ASSERT_EQ(flight.phase(), phase);
}

/** Takeoff roll in the Takeoff phase with the levers at a position, the speeds passing through the list */
void takeoffRoll(Flight& flight, double lever, std::initializer_list<double> speeds) {
    flight.set(var::Throttle1, lever);
    flight.set(var::Throttle2, lever);
    for (const double speed : speeds) {
        flight.set(var::IndicatedAirspeed, speed);
        flight.set(var::GroundSpeed, speed);
        flight.run(300);
    }
}

}  // namespace

TEST(B38mFlight, V1AndRotateAreOneCallWhenVrIsUnknown) {
    Flight flight;
    flight.set(var::VR, 0);
    stepToPhase(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 95, {50, 85, 141, 146});
    EXPECT_TRUE(flight.said("PM:v1Rotate"));
    EXPECT_FALSE(flight.said("PM:v1"));
    EXPECT_FALSE(flight.said("PM:rotate"));
}

TEST(B38mFlight, V1AndRotateAreOneCallWhenVrIsWithinThreeKnotsOfV1) {
    Flight flight;
    flight.set(var::VR, 142);
    stepToPhase(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 95, {50, 85, 141, 143, 146});
    EXPECT_TRUE(flight.said("PM:v1Rotate"));
    EXPECT_FALSE(flight.said("PM:v1"));
    EXPECT_FALSE(flight.said("PM:rotate"));
}

TEST(B38mFlight, V1AndRotateAreSeparateCallsWhenVrIsEightKnotsAboveV1) {
    Flight flight;
    flight.set(var::VR, 148);
    stepToPhase(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 95, {50, 85, 141});
    EXPECT_TRUE(flight.said("PM:v1"));
    EXPECT_FALSE(flight.said("PM:rotate"));
    takeoffRoll(flight, 95, {149});
    EXPECT_TRUE(flight.said("PM:rotate"));
    EXPECT_FALSE(flight.said("PM:v1Rotate"));
}

TEST(B38mFlight, BriefedSpeedsTakePrecedenceOverTheAircraftVariables) {
    Flight flight;
    // the aircraft variables say 140/145, the briefing 120/130
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, {{"runway", "27L"}, {"flaps", "5"}, {"v1", "120"}, {"vr", "130"}});
    stepOn(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 95, {50, 85, 121});
    EXPECT_TRUE(flight.said("PM:v1"));
    EXPECT_FALSE(flight.said("PM:rotate"));
    takeoffRoll(flight, 95, {131});
    EXPECT_TRUE(flight.said("PM:rotate"));
}

TEST(B38mFlight, BriefedV1IsUsedWhenTheAircraftHasNoSpeeds) {
    Flight flight;
    flight.set(var::V1, 0);
    flight.set(var::VR, 0);
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, {{"runway", "27L"}, {"flaps", "5"}, {"v1", "120"}});
    stepOn(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 95, {50, 85, 121});
    EXPECT_TRUE(flight.said("PM:v1Rotate"));
}

TEST(B38mFlight, ThrustSetIsCalledWithTheLeversAtSeventyPercentAtFortyKnots) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 70, {20, 45});
    EXPECT_TRUE(flight.said("PM:thrustSet"));
}

TEST(B38mFlight, ThrustSetWithTheLeversAtFiftyPercentIsCalledAtSixtyKnots) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 50, {20, 45, 55});
    EXPECT_FALSE(flight.said("PM:thrustSet"));
    takeoffRoll(flight, 50, {62});
    EXPECT_TRUE(flight.said("PM:thrustSet"));
}

TEST(B38mFlight, ThrustSetIsSkippedFromEightyKnots) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Takeoff);
    takeoffRoll(flight, 30, {20, 30, 82});
    EXPECT_FALSE(flight.said("PM:thrustSet"));
    EXPECT_TRUE(flight.said("PM:eightyKnots"));
    EXPECT_TRUE(flight.said("PF:check"));
}

TEST(B38mFlight, OneThousandToGoIsAnsweredByCheck) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Climb);
    flight.set(var::SelectedAltitude, 35000);
    flight.set(var::IndicatedAltitude, 12000);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(500);
    flight.set(var::IndicatedAltitude, 34100);
    flight.run(500);
    ASSERT_TRUE(flight.said("PM:oneThousandToGo"));
    const auto& spoken = flight.spoken();
    const auto call = std::find(spoken.begin(), spoken.end(), "PM:oneThousandToGo");
    ASSERT_NE(std::next(call), spoken.end());
    EXPECT_EQ(*std::next(call), "PF:check");
}

TEST(B38mFlight, FlapsOneIsNotOfferedInTheDescentButInTheApproach) {
    Flight flight;
    stepToPhase(flight, FlightPhase::Descent);
    flight.set(var::OnGround, 0);
    flight.set(var::RadioAltitude, 14000);
    flight.set(var::IndicatedAltitude, 15000);
    flight.set(var::VerticalSpeed, -1500);
    flight.set(var::IndicatedAirspeed, 230);
    flight.run(300);
    ASSERT_EQ(flight.phase(), FlightPhase::Descent);
    EXPECT_NE(flight.nextAction(), "Flaps 1");
    ASSERT_TRUE(flight.step(1));
    ASSERT_EQ(flight.phase(), FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::RadioAltitude, 3000);
    flight.set(var::IndicatedAltitude, 3600);
    flight.set(var::VerticalSpeed, -700);
    flight.set(var::IndicatedAirspeed, 200);
    flight.settle();
    ASSERT_EQ(flight.phase(), FlightPhase::Approach);
    if (flight.nextAction() == "APPROACH checklist") {
        flight.readChecklist();
    }
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
}

// --- Engine start led by the first officer -----------------------------------------------------------------------------

TEST(B38mFlight, EngineStartIsOfferedOnceTheBeforeStartChecklistAndFlowAreDone) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::BeaconLight, 0);
    for (int i = 0; i < 4000 && flight.phase() == FlightPhase::Preflight; ++i) {
        if (!flight.crew().preflightAccelerated()) {
            flight.crew().togglePreflightAcceleration();
        }
        flight.run(1000);
    }
    EXPECT_EQ(flight.nextAction(), "BEFORE START checklist");
    flight.readChecklist();
    // the beacon is not on yet: the before start flow has not run
    flight.run(5000);
    EXPECT_EQ(flight.nextAction(), "");
    flight.set(var::BeaconLight, 1);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "");  // the flow is running
    flight.settle();
    EXPECT_EQ(flight.nextAction(), "Start engine 2");
}

TEST(B38mFlight, EngineStartDefaultsToTwoThenOneWithThePacksOffForTheFirstEngineOnly) {
    Flight flight;
    readyForEngineStart(flight);
    ASSERT_EQ(flight.nextAction(), "Start engine 2");
    flight.press();
    // "Start engine two." (captain), "Check." (first officer, who acts while answering)
    ASSERT_GE(flight.speechIndex("PF:startEngineTwo"), 0);
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(flight.speechIndex("PF:startEngineTwo")) + 1], "PM:check");
    flight.run(4000);
    // the packs OFF (left, then right), then the start switch of engine 2 to GND
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Off);
    EXPECT_EQ(flight.value(var::RightPack), b38m::pack::Off);
    const auto& log = flight.eventLog();
    const auto at = [&log](const std::string& event) {
        return static_cast<int>(std::find(log.begin(), log.end(), event) - log.begin());
    };
    const int leftOff = at("B:PNEUMATICS_L_PACK=2");
    const int rightOff = at("B:PNEUMATICS_R_PACK=2");
    const int gnd2 = at("B:ENGINE_IGNITION_2=0");
    ASSERT_LT(gnd2, static_cast<int>(log.size()));
    EXPECT_LT(leftOff, rightOff);
    EXPECT_LT(rightOff, gnd2);
    const auto gnd2Time = flight.eventTime(var::EngineStartSwitch2, b38m::ignition::Ground);
    EXPECT_EQ(flight.eventTime(var::EngineStartSwitch1, b38m::ignition::Ground), -1);

    // the second engine is not offered while the first one starts
    flight.set(var::Engine2Starter, 1);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::EngineStart);
    EXPECT_EQ(flight.nextAction(), "");
    flight.set(var::Engine2Starter, 0);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    flight.set(var::EngineStartSwitch2, b38m::ignition::Off);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:starterCutout"));

    // engine 1: the same dialogue, the packs are left alone
    ASSERT_EQ(flight.nextAction(), "Start engine 1");
    const auto packEvents = flight.eventTime(var::LeftPack, b38m::pack::Off, 1);
    flight.press();
    ASSERT_GE(flight.speechIndex("PF:startEngineOne"), 0);
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(flight.speechIndex("PF:startEngineOne")) + 1], "PM:check");
    flight.run(4000);
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Off, 1), packEvents);
    EXPECT_EQ(packEvents, -1);
    EXPECT_GT(flight.eventTime(var::EngineStartSwitch1, b38m::ignition::Ground), gnd2Time);
    runEngineStart(flight, 1);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::AfterStart);
    EXPECT_NE(flight.nextAction(), "Start engine 1");
    EXPECT_NE(flight.nextAction(), "Start engine 2");
    // each order was answered once
    EXPECT_EQ(std::count(flight.spoken().begin(), flight.spoken().end(), "PF:startEngineTwo"), 1);
    EXPECT_EQ(std::count(flight.spoken().begin(), flight.spoken().end(), "PF:startEngineOne"), 1);
}

TEST(B38mFlight, EngineStartFollowsTheBriefedOneThenTwo) {
    Flight flight;
    readyForEngineStart(flight, "1 then 2");
    ASSERT_EQ(flight.nextAction(), "Start engine 1");
    flight.press();
    EXPECT_GE(flight.speechIndex("PF:startEngineOne"), 0);
    flight.run(4000);
    EXPECT_EQ(flight.value(var::LeftPack), b38m::pack::Off);
    EXPECT_EQ(flight.value(var::EngineStartSwitch1), b38m::ignition::Ground);
    EXPECT_EQ(flight.eventTime(var::EngineStartSwitch2, b38m::ignition::Ground), -1);
    runEngineStart(flight, 1);
    flight.run(500);
    ASSERT_EQ(flight.nextAction(), "Start engine 2");
    flight.press();
    EXPECT_GE(flight.speechIndex("PF:startEngineTwo"), 0);
    flight.run(4000);
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Off, 1), -1);
    runEngineStart(flight, 2);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::AfterStart);
}

TEST(B38mFlight, PacksAlreadyOffAreNotSwitchedOffAgainForTheFirstEngine) {
    Flight flight;
    readyForEngineStart(flight);
    flight.set(var::LeftPack, b38m::pack::Off);
    flight.set(var::RightPack, b38m::pack::Off);
    flight.press();
    flight.run(4000);
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Off), -1);
    EXPECT_EQ(flight.value(var::EngineStartSwitch2), b38m::ignition::Ground);
}

TEST(B38mFlight, EngineStartedByTheCaptainIsTreatedAsDone) {
    Flight flight;
    readyForEngineStart(flight);
    ASSERT_EQ(flight.nextAction(), "Start engine 2");
    // the captain sets the start switch of engine 2 to GND himself
    flight.set(var::EngineStartSwitch2, b38m::ignition::Ground);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "");
    runEngineStart(flight, 2);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Start engine 1");
    EXPECT_FALSE(flight.said("PF:startEngineTwo"));
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Off), -1);
}

TEST(B38mFlight, EngineStartedByTheCaptainInTheOtherOrderLeavesTheOtherEngineToTheCrew) {
    Flight flight;
    readyForEngineStart(flight);
    // engine 1 first although "2 then 1" was briefed
    flight.set(var::EngineStartSwitch1, b38m::ignition::Ground);
    flight.set(var::Engine1Starter, 1);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "");
    runEngineStart(flight, 1);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Start engine 2");
    flight.press();
    flight.run(4000);
    EXPECT_EQ(flight.value(var::EngineStartSwitch2), b38m::ignition::Ground);
    EXPECT_EQ(flight.eventTime(var::LeftPack, b38m::pack::Off), -1);
}

TEST(B38mFlight, BothEnginesStartedByTheCaptainEndTheOrders) {
    Flight flight;
    readyForEngineStart(flight);
    startEngines(flight);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::AfterStart);
    EXPECT_NE(flight.nextAction(), "Start engine 1");
    EXPECT_NE(flight.nextAction(), "Start engine 2");
    EXPECT_FALSE(flight.said("PF:startEngineTwo"));
}

TEST(B38mFlight, ForcedPhaseBackToTheBeforeStartOffersTheEngineStartAgain) {
    Flight flight;
    readyForEngineStart(flight);
    orderEngineStart(flight, "Start engine 2", 2);
    orderEngineStart(flight, "Start engine 1", 1);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);
    flight.set(var::Engine1Combustion, 0);
    flight.set(var::Engine2Combustion, 0);
    flight.set(var::Engine1N2, 0);
    flight.set(var::Engine2N2, 0);
    ASSERT_TRUE(flight.step(-1));
    ASSERT_TRUE(flight.step(-1));
    EXPECT_EQ(flight.phase(), FlightPhase::BeforeStart);
    flight.readChecklist();
    flight.settle();
    EXPECT_EQ(flight.nextAction(), "Start engine 2");
}

// --- "Clear on the left / right": taxi lights ----------------------------------------------------------------------------

namespace {

void lightsOff(Flight& flight) {
    for (const auto light : {var::TaxiLight, var::RunwayTurnoffLeft, var::RunwayTurnoffRight}) {
        flight.set(light, 1);
    }
}

/** Both engines running, the flight control check and the before taxi checklist done, stopped on the ramp (AfterStart) */
void afterBeforeTaxiChecklist(Flight& flight) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    flight.set(var::BeaconLight, 1);
    ASSERT_TRUE(flight.step(1));
    ASSERT_TRUE(flight.step(1));
    flight.run(100);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);
    lightsOff(flight);
    flight.settle();  // before taxi flow
    ASSERT_EQ(flight.nextAction(), "Flight control check");
    flight.press();
    for (const auto axis : {var::YokeY, var::YokeX, var::RudderPedal}) {
        for (const double value : {-1.0, 1.0, 0.0}) {
            flight.set(axis, value);
            flight.run(500);
        }
    }
    ASSERT_EQ(flight.nextAction(), "BEFORE TAXI checklist");
    flight.readChecklist();
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);
    flight.set(var::GroundSpeed, 0);
    lightsOff(flight);
}

}  // namespace

TEST(B38mFlight, ClearLeftSwitchesTheRunwayTurnoffAndTaxiLightsOnWithClearRight) {
    Flight flight;
    afterBeforeTaxiChecklist(flight);
    ASSERT_EQ(flight.nextAction(), "Clear on the left");
    flight.press();
    EXPECT_EQ(flight.spoken().back(), "PF:clearLeft");
    flight.settle();
    EXPECT_TRUE(flight.said("PM:clearRight"));
    EXPECT_LT(flight.speechTime("PF:clearLeft"), flight.speechTime("PM:clearRight"));
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 0.0);
    EXPECT_EQ(flight.value(var::TaxiLight), 0.0);
    // after the answer, not offered again
    EXPECT_NE(flight.nextAction(), "Clear on the left");
}

TEST(B38mFlight, ClearLeftIsOfferedOnceInTheTaxiPhaseWhileStoppedBeforeTheBeforeTakeoffChecklist) {
    Flight flight;
    afterBeforeTaxiChecklist(flight);
    // the captain starts taxiing before asking: the offer does not hold the before takeoff checklist while moving
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Taxi);
    EXPECT_EQ(flight.nextAction(), "BEFORE TAKEOFF checklist");
    // stopped at a crossing, still before the checklist: the lights are asked for first
    flight.set(var::GroundSpeed, 0);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Clear on the left");
    flight.press();
    flight.settle();
    EXPECT_EQ(flight.value(var::TaxiLight), 0.0);
    EXPECT_EQ(flight.nextAction(), "BEFORE TAKEOFF checklist");
}

TEST(B38mFlight, ClearLeftIsNotOfferedWhenTheLightsAreOnAlready) {
    Flight flight;
    afterBeforeTaxiChecklist(flight);
    for (const auto light : {var::TaxiLight, var::RunwayTurnoffLeft, var::RunwayTurnoffRight}) {
        flight.set(light, 0);
    }
    EXPECT_NE(flight.nextAction(), "Clear on the left");
    // a single light still off: offered, and only that one is switched
    flight.set(var::TaxiLight, 1);
    EXPECT_EQ(flight.nextAction(), "Clear on the left");
    flight.press();
    flight.settle();
    EXPECT_EQ(flight.value(var::TaxiLight), 0.0);
    EXPECT_EQ(flight.eventTime(var::RunwayTurnoffLeft, 0.0), -1);
}

TEST(B38mFlight, ClearLeftIsNotOfferedBeforeTheBeforeTaxiChecklist) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    ASSERT_TRUE(flight.step(1));
    ASSERT_TRUE(flight.step(1));
    flight.run(100);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);
    lightsOff(flight);
    flight.settle();
    EXPECT_EQ(flight.nextAction(), "Flight control check");
}

TEST(B38mFlight, ClearLeftDoesNotBlockTheLineUpAfterTheBeforeTakeoffChecklist) {
    Flight flight;
    afterBeforeTaxiChecklist(flight);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::Taxi);
    ASSERT_EQ(flight.nextAction(), "BEFORE TAKEOFF checklist");
    flight.readChecklist();
    // at the holding point with the lights still off: the line-up is offered
    flight.set(var::GroundSpeed, 0);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Line-up");
}

TEST(B38mFlight, TaxiLightsStillGoOffAfterTheGearUpWhenSwitchedOnByTheFirstOfficer) {
    Flight flight;
    afterBeforeTaxiChecklist(flight);
    flight.press();
    flight.settle();
    ASSERT_EQ(flight.value(var::TaxiLight), 0.0);
    for (int i = 0; i < 20 && flight.phase() != FlightPhase::Takeoff; ++i) {
        ASSERT_TRUE(flight.step(1));
    }
    ASSERT_EQ(flight.phase(), FlightPhase::Takeoff);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, 1);
    flight.set(var::VerticalSpeed, 2000);
    flight.run(500);
    flight.set(var::GearHandleDown, 0);
    flight.run(10000);
    EXPECT_EQ(flight.value(var::TaxiLight), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), 1.0);
}

TEST(B38mFlight, TakeoffBriefingOffersTheStartSequenceChoiceWithTwoThenOneByDefault) {
    const domain::VariableSnapshot aircraft;
    for (const auto& field : b38m::briefingFields(domain::BriefingKind::Takeoff, aircraft)) {
        if (field.key == "startSequence") {
            EXPECT_EQ(field.defaultValue, "2 then 1");
            ASSERT_EQ(field.choices.size(), 2u);
            EXPECT_EQ(field.choices[0], "2 then 1");
            EXPECT_EQ(field.choices[1], "1 then 2");
            return;
        }
    }
    FAIL() << "no start sequence field";
}

TEST(B38mFlight, ACabinCrewEventStopsTheAcceleratedPreflight) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    // accelerated whenever the first officer is idle, until the flight attendant knocks at the door
    for (int i = 0; i < 4000 && !flight.said("FX:doorKnock"); ++i) {
        if (!flight.crew().preflightAccelerated()) {
            flight.crew().togglePreflightAcceleration();
        }
        flight.run(1000);
    }
    ASSERT_TRUE(flight.said("FX:doorKnock"));
    EXPECT_FALSE(flight.crew().preflightAccelerated());
}

TEST(B38mFlight, CabinCrewEventsOfThePreflightHappenOnceAtTheirTime) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.run(4 * 60 * 1000);
    EXPECT_FALSE(flight.said("FA:attendantCabinReady"));

    // EOBT - 20 minutes: the door knock, the request to board and the answer of the captain, no PA yet
    flight.run(2 * 60 * 1000);
    const auto knock = flight.speechTime("FX:doorKnock");
    EXPECT_GE(knock, 5 * 60 * 1000);
    EXPECT_LE(knock, 5 * 60 * 1000 + 1000);
    EXPECT_GE(flight.speechIndex("FA:attendantCabinReady"), flight.speechIndex("FX:doorKnock"));
    EXPECT_GT(flight.speechIndex("PF:boardingApproved"), flight.speechIndex("FA:attendantCabinReady"));
    EXPECT_FALSE(flight.said("PA:attendantBoardingWelcome"));

    // EOBT - 5 minutes: the boarding announcement on the cabin channel, after its chime
    flight.run(14 * 60 * 1000 + 2000);
    EXPECT_GE(flight.speechTime("PA:attendantBoardingWelcome"), 20 * 60 * 1000);
    EXPECT_LE(flight.speechTime("PA:attendantBoardingWelcome"), 20 * 60 * 1000 + 1000);
    EXPECT_LT(flight.speechIndex("FX:paChime"), flight.speechIndex("PA:attendantBoardingWelcome"));
    EXPECT_FALSE(flight.said("PA:attendantDoorsArm"));

    // the pedestal preflight is done long before, but the doors wait for the last minute of the preparation
    flight.run(8 * 60 * 1000 + 53 * 1000);  // T+28:55
    EXPECT_FALSE(flight.said("PA:attendantDoorsArm"));

    // last minute: doors armed on the PA, the interphone call 12 s later with the captain's thanks
    flight.run(65 * 1000);  // T+30:00
    ASSERT_TRUE(flight.said("PA:attendantDoorsArm"));
    EXPECT_GE(flight.speechTime("PA:attendantDoorsArm"), 29 * 60 * 1000);
    EXPECT_LT(flight.speechTime("PA:attendantDoorsArm"), 30 * 60 * 1000);
    EXPECT_EQ(flight.speechTime("FA:attendantDoorsArmed") - flight.speechTime("PA:attendantDoorsArm"),
              app::crew::DOORS_ARMED_DELAY_MS);
    // doors-armed thank-you is the second PF:thankYou (the first answers the dispatcher at 15 min)
    EXPECT_GT(flight.speechIndex("PF:thankYou", 1), flight.speechIndex("FA:attendantDoorsArmed"));
    EXPECT_EQ(std::count(flight.spoken().begin(), flight.spoken().end(), "FA:attendantCabinReady"), 1);
    EXPECT_EQ(std::count(flight.spoken().begin(), flight.spoken().end(), "PA:attendantDoorsArm"), 1);
}

TEST(B38mFlight, CabinCrewSettingOffSilencesTheCabinAndItsCockpitReplies) {
    Flight flight;
    flight.set(domain::session::CabinCrewEnabled, 0);
    flight.set(domain::session::DispatcherEnabled, 0);  // the dispatcher has his own setting
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.run(27 * 60 * 1000);
    for (const auto& phrase : flight.spoken()) {
        EXPECT_TRUE(phrase.starts_with("PM:") || phrase.starts_with("PF:")) << phrase;
        EXPECT_NE(phrase, "PF:boardingApproved");
        EXPECT_NE(phrase, "PF:thankYou");
    }
    EXPECT_FALSE(flight.said("FX:doorKnock"));
}

TEST(B38mFlight, SafetyDemonstrationStartsWithTheFirstEngineAndTheLightsAreDimmedAtNight) {
    Flight flight;
    readyForEngineStart(flight);
    flight.set(var::TimeOfDay, 3);  // night
    EXPECT_FALSE(flight.said("PA:attendantSafetyDemo"));
    orderEngineStart(flight, "Start engine 2", 2);
    EXPECT_TRUE(flight.said("PA:attendantSafetyDemo"));
    EXPECT_LT(flight.speechIndex("PA:attendantSafetyDemo"), flight.speechIndex("PA:attendantDimLights"));
    orderEngineStart(flight, "Start engine 1", 1);
    EXPECT_EQ(std::count(flight.spoken().begin(), flight.spoken().end(), "PA:attendantSafetyDemo"), 1);
}

TEST(B38mFlight, ALongAnnouncementOnTheCabinChannelDoesNotDelayTheFlowsOfTheFirstOfficer) {
    Flight flight;
    readyForEngineStart(flight);
    // the demonstration plays for four minutes: the cabin channel is busy but the cockpit is not told to wait
    flight.set(domain::session::CabinBusy, 1);
    orderEngineStart(flight, "Start engine 2", 2);
    orderEngineStart(flight, "Start engine 1", 1);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);
    flight.settle();  // before taxi flow of the first officer
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Five);
    EXPECT_TRUE(flight.said("PA:attendantSafetyDemo"));

    // cabin secure waits for the end of the demonstration, then comes with the first officer's answer
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 15);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::Taxi);
    EXPECT_FALSE(flight.said("FA:attendantCabinSecure"));
    flight.set(domain::session::CabinBusy, 0);
    flight.run(500);
    EXPECT_TRUE(flight.said("FA:attendantCabinSecure"));
    EXPECT_GT(flight.speechIndex("PM:foThanks"), flight.speechIndex("FA:attendantCabinSecure"));
    EXPECT_GT(flight.speechIndex("PM:cabinSecure"), flight.speechIndex("PM:foThanks"));
}

TEST(B38mFlight, TheDispatcherBringsTheLoadSheetOnceWithoutBlockingTheCrew) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.run(app::crew::DISPATCHER_AT_MS - 5000);
    EXPECT_FALSE(flight.said("DI:dispatcherLoadSheet"));
    EXPECT_TRUE(flight.loadSheets().empty());
    flight.run(10000);
    EXPECT_TRUE(flight.said("DI:dispatcherLoadSheet"));
    // the door knock comes right before the dispatcher
    const int index = flight.speechIndex("DI:dispatcherLoadSheet");
    ASSERT_GE(index, 1);
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(index) - 1], "FX:doorKnock");
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(index) + 1], "PF:thankYou");
    EXPECT_EQ(flight.loadSheets().size(), 1u);
    // nobody signs: the flows of the first officer go on and the dispatcher does not come again
    flight.run(15 * 60 * 1000);
    EXPECT_TRUE(flight.said("PA:attendantDoorsArm"));  // said when the pedestal flow of the first officer is done
    EXPECT_EQ(std::count(flight.spoken().begin(), flight.spoken().end(), "DI:dispatcherLoadSheet"), 1);
    EXPECT_EQ(flight.loadSheets().size(), 1u);
}

TEST(B38mFlight, TheDispatcherSettingIsIndependentOfTheCabinCrew) {
    Flight flight;
    flight.set(domain::session::CabinCrewEnabled, 0);
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.run(app::crew::DISPATCHER_AT_MS + 10000);
    EXPECT_TRUE(flight.said("DI:dispatcherLoadSheet"));
    EXPECT_FALSE(flight.said("FA:attendantCabinReady"));
}

// --- approach: configuration orders at any time, go-around, minimums -------------------------------------------------------

namespace {

/** In the approach phase, in the air, the approach checklist done, in the given configuration */
void inTheApproach(Flight& flight, bool gearDown, int flapsIndex, double ias, double radioAltitude = 2500) {
    stepToPhase(flight, FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::GearHandleDown, gearDown ? 1 : 0);
    flight.set(var::FlapsHandleIndex, flapsIndex);
    flight.set(var::IndicatedAirspeed, ias);
    flight.set(var::IndicatedAltitude, radioAltitude + 500);
    flight.set(var::RadioAltitude, radioAltitude);
    flight.set(var::VerticalSpeed, -700);
    flight.run(500);
    if (flight.nextAction() == "APPROACH checklist") {
        flight.readChecklist();
    }
}

std::vector<std::string> freeOrderIds(Flight& flight) {
    std::vector<std::string> ids;
    for (const auto& order : flight.crew().freeOrders(0, flight.aircraft(), domain::Seat::FirstOfficer)) {
        ids.push_back(order.id);
    }
    return ids;
}

bool contains(const std::vector<std::string>& list, const std::string& item) {
    return std::find(list.begin(), list.end(), item) != list.end();
}

}  // namespace

TEST(B38mFlight, TheGearCanBeAskedForAtAnyTimeOfTheApproachAndTheFlowsOfTheGearRun) {
    Flight flight;
    inTheApproach(flight, false, b38m::flaps::Up, 210);
    ASSERT_EQ(flight.nextAction(), "Flaps 1");
    // the sequence offers the flaps one; the gear down is possible besides it, the flaps five is not (it is next)
    auto ids = freeOrderIds(flight);
    EXPECT_TRUE(contains(ids, "gearDown"));
    EXPECT_TRUE(contains(ids, "flapsOne"));
    EXPECT_FALSE(contains(ids, "flapsFive"));

    flight.set(var::RunwayTurnoffLeft, LIGHT_OFF);
    flight.set(var::RunwayTurnoffRight, LIGHT_OFF);
    flight.giveFreeOrder("gearDown");
    EXPECT_EQ(flight.value(var::GearHandleDown), 1.0);
    EXPECT_EQ(flight.value(var::SpeedbrakeArmed), 1.0);
    EXPECT_TRUE(flight.said("PF:gearDown"));
    EXPECT_TRUE(flight.said("PM:gearDown"));
    // the gear flows run as they do with the gear of the sequence
    flight.set(var::IndicatedAirspeed, 200);
    flight.run(10000);
    EXPECT_EQ(flight.value(var::RunwayTurnoffLeft), LIGHT_ON);
    EXPECT_EQ(flight.value(var::RunwayTurnoffRight), LIGHT_ON);
    // the gear down is not offered again, the sequence goes on with the flaps
    EXPECT_FALSE(contains(freeOrderIds(flight), "gearDown"));
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    flight.press();
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Five);
    // with the gear already down the order is "flaps fifteen" and the gear is not touched again
    EXPECT_EQ(flight.nextAction(), "Gear down, flaps 15");
    EXPECT_EQ(flight.crew().primarySpeech(0, flight.aircraft(), domain::Seat::FirstOfficer),
              std::vector<std::string>{"flapsFifteen"});
    const int gearCommands = flight.gearDownCommands();
    flight.set(var::IndicatedAirspeed, 180);
    flight.press();
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Fifteen);
    EXPECT_TRUE(flight.said("PM:flapsFifteen"));
    EXPECT_EQ(flight.gearDownCommands(), gearCommands);
}

TEST(B38mFlight, TheGearOrderTooFastIsAnsweredCheckSpeedAndNothingMoves) {
    Flight flight;
    inTheApproach(flight, false, b38m::flaps::Up, 285);
    flight.giveFreeOrder("gearDown");
    EXPECT_TRUE(flight.said("PF:gearDown"));
    EXPECT_TRUE(flight.said("PM:checkSpeed"));
    EXPECT_EQ(flight.value(var::GearHandleDown), 0.0);
}

TEST(B38mFlight, TheFlapsStayInSequenceInTheFreeOrders) {
    Flight flight;
    inTheApproach(flight, true, b38m::flaps::One, 200);
    const auto ids = freeOrderIds(flight);
    EXPECT_TRUE(contains(ids, "flapsFive"));
    EXPECT_FALSE(contains(ids, "gearDownFlapsFifteen"));
    EXPECT_FALSE(contains(ids, "flapsThirty"));
    EXPECT_FALSE(contains(ids, "gearDown"));  // the gear is down
    // not during the descent or the cruise: only in the approach
    Flight cruise;
    stepToPhase(cruise, FlightPhase::Cruise);
    EXPECT_TRUE(freeOrderIds(cruise).empty());
}

TEST(B38mFlight, TheSecondaryButtonCallsTheGoAroundWithTheGearDownAndTheFlapsFifteenFollows) {
    Flight flight;
    inTheApproach(flight, true, b38m::flaps::Thirty, 145, 800);
    flight.press();  // the landing checklist, being read
    ASSERT_TRUE(flight.crew().checklistRunner().running());
    ASSERT_TRUE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.press(domain::CrewInput::Secondary);
    EXPECT_EQ(flight.phase(), FlightPhase::GoAround);
    EXPECT_FALSE(flight.crew().checklistRunner().running());
    EXPECT_TRUE(flight.said("PF:goAroundFlapsFifteen"));
    EXPECT_TRUE(flight.said("PM:flapsFifteen"));
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Fifteen);
    // the checklists are offered again for the next approach
    EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::Approach));
    EXPECT_FALSE(flight.crew().doneChecklists().contains(b38m::checklist::Landing));
    // the rest of the procedure: positive rate, gear up on the order of the captain, flaps on his orders
    flight.set(var::Throttle1, 95);
    flight.set(var::Throttle2, 95);
    flight.set(var::VerticalSpeed, 2000);
    flight.set(var::RadioAltitude, 120);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:positiveRate"));
    EXPECT_EQ(flight.nextAction(), "Gear up");
    flight.press();
    EXPECT_EQ(flight.value(var::GearHandleDown), 0.0);
    EXPECT_EQ(flight.phase(), FlightPhase::GoAround);
}

TEST(B38mFlight, TheGoAroundCallWithTheFlapsAlreadyAtFifteenIsOnlyAcknowledged) {
    Flight flight;
    inTheApproach(flight, true, b38m::flaps::Fifteen, 150, 400);
    flight.press(domain::CrewInput::Secondary);
    ASSERT_EQ(flight.phase(), FlightPhase::GoAround);
    EXPECT_TRUE(flight.said("PF:goAroundFlapsFifteen"));
    EXPECT_TRUE(flight.said("PM:check"));
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Fifteen);
}

TEST(B38mFlight, TheGoAroundCannotBeCalledBeforeTheGearIsDownNorAfterTheTouchdown) {
    Flight flight;
    inTheApproach(flight, false, b38m::flaps::Five, 180, 1500);
    EXPECT_FALSE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.press(domain::CrewInput::Secondary);  // skips the pending order, as before
    EXPECT_EQ(flight.phase(), FlightPhase::Approach);
    EXPECT_FALSE(flight.said("PF:goAroundFlapsFifteen"));

    flight.set(var::GearHandleDown, 1);
    EXPECT_TRUE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.set(var::RadioAltitude, 30);
    flight.run(300);
    ASSERT_EQ(flight.phase(), FlightPhase::Landing);
    EXPECT_TRUE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.set(var::OnGround, 1);
    flight.set(var::RadioAltitude, 0);
    EXPECT_FALSE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
}

TEST(B38mFlight, ContinueAtTheMinimumsIsAnsweredCheck) {
    Flight flight;
    inTheApproach(flight, true, b38m::flaps::Thirty, 145, 600);
    flight.brief(domain::BriefingKind::Approach, {{"minimums", "200"}});
    EXPECT_FALSE(flight.crew().minimumsContinueAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.set(var::RadioAltitude, 280);
    EXPECT_TRUE(flight.crew().minimumsContinueAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.continueAtMinimums();
    EXPECT_TRUE(flight.said("PF:minimumsContinue"));
    EXPECT_TRUE(flight.said("PM:check"));
    EXPECT_EQ(flight.phase(), FlightPhase::Approach);
    EXPECT_EQ(flight.value(var::FlapsHandleIndex), b38m::flaps::Thirty);
}
