// A complete flight of the Fenix A320 family with the crew: preflight, checklists, flows, orders, callouts, parking, and the
// procedures, monitors and the flight control check on their own. The aircraft is a table of variables the crew's cockpit
// actions are applied to.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <span>
#include <string>
#include <vector>

#include "aircraft/a32x/A32xControls.h"
#include "application/ports/CabinPanelPort.h"
#include "aircraft/a32x/A32xSop.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/a32x/checklists/A32xChecklists.h"
#include "aircraft/a32x/checks/A32xBrakeCheck.h"
#include "aircraft/a32x/checks/A32xFlightControlCheck.h"
#include "aircraft/a32x/flows/A32xFlows.h"
#include "aircraft/a32x/procedures/A32xProcedures.h"
#include "domain/ActionPlan.h"
#include "domain/Crew.h"
#include "domain/SessionVariables.h"

using namespace vc;
using domain::FlightPhase;
namespace var = a32x::var;

namespace {

/** The FAP of the Fenix as a fake: what was asked of it, in order */
class FakeCabinPanel final : public app::CabinPanelPort {
public:
    void setCabinReady(bool ready) override { cabinReady.push_back(ready); }

    std::vector<bool> cabinReady;
};

class Flight {
public:
    explicit Flight(std::shared_ptr<app::CabinPanelPort> panel = nullptr)
        : crew_(std::make_unique<a32x::A32xSop>(std::move(panel))) {
        set(var::AircraftType, 3);
        set(var::OnGround, 1);
        set(var::ParkingBrake, 1);
        set(var::IndicatedAltitude, 600);
        set(var::PressureAltitude, 600);
        set(var::RadioAltitude, 0);
        set(var::Qnh, 1013);
        set(var::FuelQuantity, 12400);
        set(var::EngineMode, 1);
        set(var::Speedbrake, 1);
        set(var::ThrottleLeft, 2);
        set(var::ThrottleRight, 2);
        set(var::PerfV1, 140);
        set(var::PerfVr, 145);
        set(var::PerfV2, 150);
        set(var::GearPosition, 1);
        set(var::Flaps, 0);
        // radar off, transponder and TCAS in STBY, baros in QNH 1013, the MIP lamps out
        set(var::WeatherRadarSys, 1);
        for (const auto name : {var::PredictiveWindshear, var::WeatherRadarMultiscan, var::WeatherRadarGcs,
                                var::XpdrOperation, var::XpdrAltReporting, var::TcasMode, var::TerrainOnNdFo, var::TerrainOnNdFoLamp,
                                var::Efis1BaroStd, var::Efis2BaroStd}) {
            set(name, 0);
        }
        set(var::Efis1Qnh, 1);
        set(var::Efis2Qnh, 1);
        set(var::Efis1BaroHpa, 1013);
        set(var::Efis2BaroHpa, 1013);
        set(var::Efis1BaroMode, 1);
        set(var::Efis1BaroInch, 29.92);
        for (const auto name : var::Autobrake) {
            set(name, 0);
        }
        for (const auto name : var::AutobrakeLamp) {
            set(name, 0);
        }
        set(var::NoseLight, 0);
        set(var::RunwayTurnoff, 0);
        set(var::WingLights, 0);
        set(var::TimeOfDay, 1);
        // cold and dark: the switches the captain handles are off
        for (const auto name : {var::Signs, var::SignsSmoking, var::ApuMaster, var::ApuStart, var::ApuBleed, var::Beacon,
                                var::ApuAvail, var::BrakeLeft, var::BrakeRight}) {
            set(name, 0);
        }
        for (const auto name : var::FuelPumps) {
            set(name, 0);
        }
    }

    void set(std::string_view name, double value) { aircraft_.set(name, value); }
    [[nodiscard]] double value(std::string_view name) const { return aircraft_.read(name); }

    void run(domain::TimeMs ms) {
        for (domain::TimeMs elapsed = 0; elapsed < ms; elapsed += 100) {
            now_ += 100;
            apply(crew_.update(now_, aircraft_, domain::Seat::FirstOfficer, false));
        }
    }

    void press(domain::CrewInput input = domain::CrewInput::Primary) {
        apply(crew_.handle(input, now_, aircraft_, domain::Seat::FirstOfficer));
        run(100);
    }

    void readChecklist() {
        press();
        for (int i = 0; i < 40 && crew_.checklistRunner().running(); ++i) {
            if (crew_.checklistRunner().step() == domain::ChecklistStep::AwaitingResponse) {
                press();
            } else {
                run(500);
            }
        }
        ASSERT_FALSE(crew_.checklistRunner().running()) << crew_.checklistRunner().currentItemName().value_or("");
        run(3000);
    }

    void settle() { run(75000); }  // the longest flow (after landing) lasts about a minute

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

    void brief(domain::BriefingKind kind, domain::BriefingValues values) {
        auto output = crew_.performBriefing(kind, values, now_, aircraft_, domain::Seat::FirstOfficer);
        ASSERT_TRUE(output.has_value());
        apply(std::move(*output));
    }

    bool step(int direction) {
        auto output = crew_.stepPhase(direction, now_, aircraft_, domain::Seat::FirstOfficer);
        if (!output) {
            return false;
        }
        apply(std::move(*output));
        return true;
    }

    /** Forces the phase forward to a later one (the crew marks what it skipped as done) */
    void forcePhase(FlightPhase target) {
        for (int i = 0; i < 30 && phase() != target; ++i) {
            // beyond the takeoff the aircraft is in the air, or the phase machine would go back to the taxi
            if (target >= FlightPhase::AfterTakeoff && target <= FlightPhase::Landing) {
                set(var::OnGround, 0);
                set(var::RadioAltitude, 3000);
                set(var::IndicatedAltitude, 4000);
                set(var::IndicatedAirspeed, 220);
                set(var::GroundSpeed, 220);
            }
            ASSERT_TRUE(step(1)) << "stuck in the phase " << static_cast<int>(phase());
            run(100);
        }
        ASSERT_EQ(phase(), target);
    }

    [[nodiscard]] FlightPhase phase() const { return crew_.phase(); }
    [[nodiscard]] std::string nextAction() const {
        return crew_.nextPrimaryAction(now_, aircraft_, domain::Seat::FirstOfficer).label;
    }
    [[nodiscard]] bool said(const std::string& phrase) const {
        return std::find(spoken_.begin(), spoken_.end(), phrase) != spoken_.end();
    }
    [[nodiscard]] int count(const std::string& phrase) const {
        return static_cast<int>(std::count(spoken_.begin(), spoken_.end(), phrase));
    }
    [[nodiscard]] int index(const std::string& phrase) const {
        const auto it = std::find(spoken_.begin(), spoken_.end(), phrase);
        return it == spoken_.end() ? -1 : static_cast<int>(it - spoken_.begin());
    }
    [[nodiscard]] const std::vector<std::string>& spoken() const { return spoken_; }
    /** The values written to a variable, in order */
    [[nodiscard]] std::vector<double> writes(std::string_view name) const {
        std::vector<double> result;
        for (const auto& write : writes_) {
            if (write.first == name) {
                result.push_back(write.second);
            }
        }
        return result;
    }
    /** Position of the first write to a variable among all the writes, -1 if none */
    [[nodiscard]] int firstWrite(std::string_view name) const {
        const auto it = std::find_if(writes_.begin(), writes_.end(), [name](const auto& write) { return write.first == name; });
        return it == writes_.end() ? -1 : static_cast<int>(it - writes_.begin());
    }
    domain::Crew& crew() { return crew_; }

private:
    void apply(domain::CrewOutput output) {
        for (const auto& utterance : output.speech) {
            spoken_.push_back(std::string(utterance.tag()) + ":" + utterance.phrase);
            execute(domain::flatten(utterance.actions));
        }
        execute(output.actions);
    }

    void execute(const domain::CockpitActions& actions) {
        for (const auto& action : actions) {
            if (action.kind == domain::CockpitAction::Kind::SetVariable) {
                writes_.emplace_back(action.name, action.value);
                set(action.name, action.value);
                // the gear follows its lever at once, the flaps and the spoiler lever are the L-vars themselves
                if (action.name == var::GearLever) {
                    set(var::GearPosition, action.value > 0.5 ? 1.0 : 0.0);
                }
            } else if (action.kind == domain::CockpitAction::Kind::StepVariable) {
                const double current = std::isnan(value(action.name)) ? 0.0 : value(action.name);
                writes_.emplace_back(action.name, current + action.value);
                set(action.name, current + action.value);
                pushbuttons(action.name, action.value, current + action.value);
            }
        }
    }

    /** What the pushbuttons of the Fenix do: a lamp changes when the counter becomes odd (the press of a click) */
    void pushbuttons(const std::string& name, double step, double counter) {
        const bool pressed = std::lround(counter) % 2 != 0;
        for (std::size_t i = 0; i < std::size(var::Autobrake); ++i) {
            if (name == var::Autobrake[i] && pressed) {
                const bool wasLit = value(var::AutobrakeLamp[i]) > 0.5;
                for (std::size_t other = 0; other < std::size(var::AutobrakeLamp); ++other) {
                    set(var::AutobrakeLamp[other], other == i && !wasLit ? 1.0 : 0.0);
                }
            }
        }
        if (name == var::TerrainOnNdFo && pressed) {
            set(var::TerrainOnNdFoLamp, value(var::TerrainOnNdFoLamp) > 0.5 ? 0.0 : 1.0);
        }
        if (name == var::Efis1BaroStd) {
            set(var::Efis1Qnh, step > 0 ? 0.0 : 1.0);
        }
        if (name == var::Efis2BaroStd) {
            set(var::Efis2Qnh, step > 0 ? 0.0 : 1.0);
        }
    }

    domain::Crew crew_;
    domain::VariableSnapshot aircraft_;
    domain::TimeMs now_ = 0;
    std::vector<std::string> spoken_;
    std::vector<std::pair<std::string, double>> writes_;
};

void skipPreflight(Flight& flight) {
    for (int i = 0; i < 4000 && flight.phase() == FlightPhase::Preflight; ++i) {
        if (!flight.crew().preflightAccelerated()) {
            flight.crew().togglePreflightAcceleration();
        }
        flight.run(1000);
    }
}

/** The pilot flying starts the engines by hand: ENG MODE, master 2 then master 1 */
void startEngines(Flight& flight) {
    flight.set(var::EngineMode, 2);
    flight.set(var::EngineMaster2, 1);
    flight.run(3000);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    flight.run(2000);
    flight.set(var::EngineMaster1, 1);
    flight.run(3000);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.run(2000);
}

/** Ready on the ramp at the before start phase, nothing briefed */
void readyOnTheRamp(Flight& flight) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    skipPreflight(flight);
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeStart);
}

/** In the taxi phase with the engines running, the checklist down to the line done and the controls checked */
void takeoffReady(Flight& flight, domain::BriefingValues briefing = {{"conf", "2"}}) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, std::move(briefing));
    skipPreflight(flight);
    flight.forcePhase(FlightPhase::Taxi);
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 10);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.set(var::Engine2N2, 60);
    flight.set(var::Signs, 1);
    flight.set(var::Flaps, 2);
    flight.set(var::Speedbrake, 0);
    // what the after start flow switches on and the taxi checklist verifies
    flight.set(var::WeatherRadarSys, 0);
    flight.set(var::PredictiveWindshear, 1);
    flight.run(1000);
}

/** The line-up done: on the runway in the before takeoff phase, ready for the takeoff announcement */
void lineUp(Flight& flight) {
    ASSERT_EQ(flight.nextAction(), "Line-up");
    flight.press();
    flight.set(var::GroundSpeed, 0);
    flight.settle();
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeTakeoff);
}

/** After the engine start, stopped: the taxi phase, the after start flow done */
void afterStart(Flight& flight) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    skipPreflight(flight);
    startEngines(flight);
    flight.settle();
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 0);
    flight.run(1000);
}

/** The controls moved in the order of the check: elevator (up = positive, down), ailerons (left = negative, right), rudder (left, right) */
void moveFlightControls(Flight& flight) {
    for (const auto [control, first] : {std::pair{var::ElevatorPosition, 1.0}, std::pair{var::AileronPosition, -1.0},
                                        std::pair{var::RudderPosition, -1.0}}) {
        for (const double position : {first, -first, 0.0}) {
            flight.set(control, position);
            flight.run(300);
        }
    }
}

/** The pilot flying does the flight control check (the primary button is offered): sidestick and pedals, full each way */
void flightControlCheck(Flight& flight) {
    ASSERT_EQ(flight.nextAction(), "Flight control check");
    flight.press();
    moveFlightControls(flight);
    ASSERT_TRUE(flight.crew().state().isCheckDone("flightControlCheck"));
}

void takeoffRoll(Flight& flight, double speed) {
    flight.set(var::GroundSpeed, speed);
    flight.set(var::IndicatedAirspeed, speed);
    flight.run(500);
}

void liftOff(Flight& flight) {
    flight.set(var::OnGround, 0);
    flight.set(var::RadioAltitude, 40);
    flight.set(var::VerticalSpeed, 2000);
    flight.set(var::IndicatedAltitude, 640);
    flight.run(500);
}

}  // namespace

// --- the flight ------------------------------------------------------------------------------------------------------

static void completeFlight(bool lastFlight) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, {{"conf", "2"}, {"transitionAltitude", "6000"}});
    skipPreflight(flight);
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeStart);

    // preflight: batteries, ADIRS, NO SMOKING at AUTO; the APU and the seat belts are the captain's
    EXPECT_EQ(flight.value(var::Battery1), 1.0);
    EXPECT_EQ(flight.value(var::ApuMaster), 0.0);
    EXPECT_EQ(flight.value(var::ApuStart), 0.0);
    EXPECT_EQ(flight.value(var::ApuBleed), 0.0);
    EXPECT_EQ(flight.value(var::Irs1), 1.0);
    EXPECT_EQ(flight.value(var::SignsSmoking), 1.0);
    EXPECT_EQ(flight.value(var::Signs), 0.0);
    // the captain sets the seat belts himself before the start
    flight.set(var::Signs, 1);

    // cockpit preparation checklist: the fuel pumps are the captain's call, the first officer left them alone
    for (const auto pump : var::FuelPumps) {
        EXPECT_EQ(flight.value(pump), 0.0);
        EXPECT_TRUE(flight.writes(pump).empty());
    }
    EXPECT_EQ(flight.nextAction(), "COCKPIT PREPARATION checklist");
    for (const auto pump : var::FuelPumps) {
        flight.set(pump, 1);
    }
    flight.set(var::OnGround, 1);
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:cockpitPreparationChecklistComplete"));

    // the captain switches the beacon on: the before start flow of the first officer follows it, he never touches the beacon
    flight.settle();
    EXPECT_FALSE(flight.crew().state().isFlowDone(a32x::flow::BeforeStart));
    flight.set(var::Beacon, 1);
    flight.settle();
    EXPECT_TRUE(flight.writes(var::Beacon).empty());
    EXPECT_EQ(flight.value(var::TcasMode), 0.0);  // the TCAS is not armed before the start, whatever the policy
    EXPECT_EQ(flight.value(var::XpdrAltReporting), 1.0);
    EXPECT_EQ(flight.value(var::XpdrOperation), 2.0);  // ON (not AUTO) at the beacon
    EXPECT_EQ(flight.nextAction(), "BEFORE START checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:beforeStartChecklistComplete"));

    // engine start: the user's; the crew says nothing
    const auto before = flight.spoken().size();
    flight.set(var::EngineMode, 2);
    flight.set(var::EngineMaster2, 1);
    flight.run(3000);
    EXPECT_EQ(flight.phase(), FlightPhase::EngineStart);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    flight.run(2000);
    EXPECT_EQ(flight.phase(), FlightPhase::EngineStart);
    flight.set(var::EngineMaster1, 1);
    flight.run(3000);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 60);
    flight.run(2000);
    EXPECT_EQ(flight.phase(), FlightPhase::AfterStart);
    for (auto i = before; i < flight.spoken().size(); ++i) {
        EXPECT_NE(flight.spoken()[i].substr(0, 3), "PM:") << flight.spoken()[i];
    }

    // after start flow of the pilot monitoring
    flight.settle();
    EXPECT_EQ(flight.value(var::EngineMode), 1.0);
    EXPECT_EQ(flight.value(var::ApuBleed), 0.0);
    EXPECT_EQ(flight.value(var::ApuMaster), 0.0);
    EXPECT_EQ(flight.value(var::Speedbrake), 0.0);  // ground spoilers armed
    EXPECT_EQ(flight.value(var::Flaps), 2.0);        // CONF 2 as briefed
    EXPECT_EQ(flight.value(var::Autobrake[2]), 2.0);  // MAX: one click, +2 on the counter
    EXPECT_EQ(flight.value(var::AutobrakeLamp[2]), 1.0);
    EXPECT_EQ(flight.value(var::TerrainOnNdFo), 2.0);
    EXPECT_EQ(flight.value(var::TerrainOnNdFoLamp), 1.0);
    EXPECT_EQ(flight.value(var::NoseLight), 0.0);  // the taxi lights wait for "Clear on the left"
    EXPECT_EQ(flight.value(var::WeatherRadarSys), 0.0);  // SYS 1 with the after start flow
    EXPECT_EQ(flight.value(var::PredictiveWindshear), 1.0);
    EXPECT_EQ(flight.value(var::WeatherRadarMultiscan), 1.0);
    EXPECT_EQ(flight.value(var::WeatherRadarGcs), 1.0);

    // nothing of the taxi lights before the AFTER START checklist and the flight control check
    EXPECT_FALSE(flight.said("PM:clearRight"));
    EXPECT_EQ(flight.nextAction(), "AFTER START checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:afterStartChecklistComplete"));
    EXPECT_EQ(flight.value(var::NoseLight), 0.0);

    // flight control check, standing
    EXPECT_EQ(flight.nextAction(), "Flight control check");
    flight.press();
    EXPECT_TRUE(flight.said("PF:flightControlCheck"));
    moveFlightControls(flight);
    EXPECT_TRUE(flight.crew().state().isCheckDone("flightControlCheck"));
    EXPECT_EQ(flight.count("PM:neutral"), 3);
    EXPECT_FALSE(flight.said("PM:clearRight"));

    // "Clear on the left" before the taxi: the first officer answers and switches the lights on
    EXPECT_EQ(flight.nextAction(), "Clear on the left");
    flight.press();
    EXPECT_EQ(flight.spoken().back(), "PF:clearLeft");
    flight.settle();
    EXPECT_TRUE(flight.said("PM:clearRight"));
    EXPECT_LT(flight.index("PF:clearLeft"), flight.index("PM:clearRight"));
    EXPECT_EQ(flight.value(var::NoseLight), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 1.0);

    // the taxi starts: the brake check first (parking brake released, moving)
    flight.set(var::ParkingBrake, 0);
    flight.set(var::GroundSpeed, 5);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::Taxi);
    EXPECT_EQ(flight.nextAction(), "Brake check");
    flight.press();
    EXPECT_EQ(flight.spoken().back(), "PF:brakeCheck");
    flight.set(var::BrakeLeft, 0.6);
    flight.run(300);
    EXPECT_FALSE(flight.said("PM:pressureZero"));  // both pedals
    flight.set(var::BrakeRight, 0.6);
    flight.run(300);
    EXPECT_TRUE(flight.said("PM:pressureZero"));
    flight.set(var::BrakeLeft, 0);
    flight.set(var::BrakeRight, 0);
    flight.run(300);
    EXPECT_TRUE(flight.crew().state().isCheckDone("brakeCheck"));

    // taxi
    flight.set(var::GroundSpeed, 15);
    flight.settle();
    EXPECT_EQ(flight.count("PM:clearRight"), 1);
    EXPECT_EQ(flight.nextAction(), "TAXI checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:taxiChecklistComplete"));

    // line-up flow, then the line-up checklist
    flight.set(var::GroundSpeed, 0);
    ASSERT_EQ(flight.nextAction(), "Line-up");
    flight.press();
    flight.settle();
    EXPECT_EQ(flight.phase(), FlightPhase::BeforeTakeoff);
    EXPECT_EQ(flight.value(var::Strobe), 2.0);
    EXPECT_EQ(flight.value(var::NoseLight), 2.0);
    EXPECT_NE(flight.value(var::LandingLeft), 2.0);  // the landing lights come on with the "Takeoff" call, not at the line-up
    EXPECT_EQ(flight.value(var::EcamTo), 2.0);  // clicked: +2
    EXPECT_EQ(flight.value(var::XpdrOperation), 2.0);  // ON
    EXPECT_EQ(flight.value(var::TcasMode), 2.0);       // TA/RA at the line-up
    EXPECT_EQ(flight.nextAction(), "LINE-UP checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:lineUpChecklistComplete"));

    // takeoff
    EXPECT_EQ(flight.nextAction(), "Takeoff");
    flight.press();
    EXPECT_EQ(flight.phase(), FlightPhase::Takeoff);
    // the first officer answers "Check" and switches the landing lights on
    ASSERT_GE(flight.index("PF:takeoff"), 0);
    ASSERT_LT(flight.index("PF:takeoff") + 1, static_cast<int>(flight.spoken().size()));
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(flight.index("PF:takeoff")) + 1], "PM:check");
    flight.settle();
    EXPECT_EQ(flight.value(var::LandingLeft), 2.0);
    EXPECT_EQ(flight.value(var::LandingRight), 2.0);
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 45);
    // the pilot flying announces the FMA first, the thrust set call follows it
    EXPECT_FALSE(flight.said("PM:thrustSet"));
    EXPECT_EQ(flight.nextAction(), "FMA call (MAN FLEX)");
    flight.press();
    EXPECT_TRUE(flight.said("PF:fmaManFlexSrsRunway"));
    EXPECT_LT(flight.index("PF:fmaManFlexSrsRunway"), flight.index("PM:thrustSet"));
    EXPECT_TRUE(flight.said("PM:thrustSet"));
    takeoffRoll(flight, 100);
    EXPECT_TRUE(flight.said("PM:oneHundredKnots"));
    takeoffRoll(flight, 140);
    EXPECT_TRUE(flight.said("PM:v1"));
    takeoffRoll(flight, 146);
    EXPECT_TRUE(flight.said("PM:rotate"));
    liftOff(flight);
    EXPECT_TRUE(flight.said("PM:positiveClimb"));
    EXPECT_EQ(flight.nextAction(), "Gear up");
    flight.press();
    EXPECT_EQ(flight.value(var::GearLever), 0.0);
    flight.set(var::RadioAltitude, 800);
    flight.set(var::IndicatedAltitude, 1400);
    flight.settle();
    // the nose and runway turnoff lights stay on until the flaps are at zero
    EXPECT_EQ(flight.value(var::NoseLight), 2.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 1.0);
    EXPECT_EQ(flight.value(var::Speedbrake), 0.0);
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 1.0);
    EXPECT_EQ(flight.nextAction(), "Flaps 0");
    flight.press();
    flight.run(500);
    EXPECT_EQ(flight.value(var::Flaps), 0.0);
    flight.settle();
    EXPECT_EQ(flight.value(var::Speedbrake), 1.0);  // ground spoilers disarmed
    EXPECT_EQ(flight.value(var::NoseLight), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 0.0);
    // no checklist after the takeoff: the climb starts with the clean configuration
    flight.set(var::ThrottleLeft, 3);
    flight.set(var::ThrottleRight, 3);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::Climb);

    // transition altitude (6000 ft briefed): the first officer pulls STD on his EFIS and says it
    flight.set(var::WingLights, 1);  // the captain has them on
    flight.set(var::IndicatedAltitude, 5000);
    flight.run(500);
    EXPECT_FALSE(flight.said("PM:transitionStandardSet"));
    flight.set(var::IndicatedAltitude, 6100);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:transitionStandardSet"));
    EXPECT_EQ(flight.value(var::Efis2BaroStd), 1.0);
    EXPECT_EQ(flight.value(var::Efis2Qnh), 0.0);

    // ten thousand feet
    flight.set(var::IndicatedAltitude, 9000);
    flight.run(500);
    flight.set(var::IndicatedAltitude, 10100);
    flight.run(500);
    EXPECT_TRUE(flight.said("PF:tenThousandChecks"));
    EXPECT_TRUE(flight.said("PM:tenThousandFeet"));
    flight.settle();
    EXPECT_EQ(flight.value(var::LandingLeft), 0.0);  // retracted
    EXPECT_EQ(flight.value(var::LandingRight), 0.0);
    EXPECT_EQ(flight.value(var::WingLights), 0.0);  // off climbing through 10000 ft

    // cruise, approach briefing, descent
    flight.set(var::IndicatedAltitude, 35000);
    flight.set(var::PressureAltitude, 35000);
    flight.set(var::FcuAltitude, 35000);
    flight.set(var::VerticalSpeed, 0);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::Cruise);
    flight.brief(domain::BriefingKind::Approach,
                 {{"conf", "3"}, {"autobrake", "2"}, {"transitionLevel", "70"}, {"lastFlight", lastFlight ? "1" : "0"}});
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::DescentPreparation);
    flight.set(var::IndicatedAltitude, 20000);
    flight.set(var::VerticalSpeed, -2000);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::Descent);
    EXPECT_EQ(flight.nextAction(), "APPROACH checklist");
    flight.readChecklist();

    flight.set(var::IndicatedAltitude, 11000);
    flight.run(500);
    flight.set(var::IndicatedAltitude, 9500);
    flight.set(var::PressureAltitude, 9500);
    flight.set(var::VerticalSpeed, -1500);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::Approach);
    EXPECT_EQ(flight.count("PM:tenThousandFeet"), 2);
    flight.settle();
    EXPECT_EQ(flight.value(var::WingLights), 0.0);  // by day the wing lights stay off
    EXPECT_FALSE(flight.said("PM:transitionQnh"));
    // the transition level (FL070): QNH is set and read back
    flight.set(var::IndicatedAltitude, 7000);
    flight.set(var::PressureAltitude, 6900);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:transitionQnh"));
    EXPECT_EQ(flight.value(var::Efis2BaroStd), 0.0);  // pulled to 1, pushed back to 0
    EXPECT_EQ(flight.value(var::Efis2Qnh), 1.0);
    flight.set(var::IndicatedAltitude, 6900);
    flight.run(500);
    EXPECT_EQ(flight.value(var::LandingLeft), 2.0);
    EXPECT_EQ(flight.value(var::Signs), 1.0);

    // configuration orders
    flight.set(var::IndicatedAirspeed, 220);
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 1.0);
    flight.set(var::IndicatedAirspeed, 195);
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 2.0);
    EXPECT_EQ(flight.nextAction(), "Gear down");
    flight.press();
    EXPECT_EQ(flight.value(var::GearLever), 1.0);
    flight.set(var::IndicatedAirspeed, 180);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Flaps 3");
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 3.0);
    EXPECT_EQ(flight.nextAction(), "LANDING checklist");  // CONF 3 briefed: no full flaps
    flight.settle();
    EXPECT_EQ(flight.value(var::Speedbrake), 0.0);   // ground spoilers armed
    EXPECT_EQ(flight.value(var::Autobrake[1]), 2.0);  // MED as briefed (one click)
    EXPECT_EQ(flight.value(var::AutobrakeLamp[1]), 1.0);
    EXPECT_EQ(flight.value(var::AutobrakeLamp[2]), 0.0);
    EXPECT_EQ(flight.value(var::NoseLight), 2.0);
    flight.readChecklist();

    // flare and landing
    flight.set(var::RadioAltitude, 60);
    flight.set(var::IndicatedAltitude, 660);
    flight.set(var::VerticalSpeed, -700);
    flight.run(500);
    flight.set(var::RadioAltitude, 30);
    flight.set(var::Pitch, 11);
    flight.set(var::Bank, 8);
    flight.run(500);
    EXPECT_EQ(flight.phase(), FlightPhase::Landing);
    EXPECT_TRUE(flight.said("PM:pitchPitch"));
    EXPECT_TRUE(flight.said("PM:bankBank"));
    flight.set(var::OnGround, 1);
    flight.set(var::RadioAltitude, 0);
    flight.set(var::VerticalSpeed, 0);
    flight.set(var::GroundSpeed, 140);
    flight.set(var::IndicatedAirspeed, 140);
    flight.run(500);
    flight.set(var::SpoilersLeft, 100);
    flight.set(var::ThrottleLeft, 1);
    flight.set(var::ThrottleRight, 1);
    flight.set(var::Reverser1, 80);
    flight.set(var::Reverser2, 80);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:spoilers"));
    EXPECT_TRUE(flight.said("PM:reverseGreen"));
    for (double speed = 140; speed > 60; speed -= 6) {
        flight.set(var::GroundSpeed, speed);
        flight.set(var::IndicatedAirspeed, speed);
        flight.run(1000);
    }
    EXPECT_TRUE(flight.said("PM:decel"));
    EXPECT_TRUE(flight.said("PM:seventyKnots"));
    EXPECT_FALSE(flight.said("PM:noSpoilers"));
    EXPECT_FALSE(flight.said("PM:noReverse"));
    EXPECT_FALSE(flight.said("PM:noDecel"));

    // vacated: the pilot flying disarms the spoilers, the after landing flow follows
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.set(var::ThrottleLeft, 2);
    flight.set(var::ThrottleRight, 2);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::AfterLanding);
    flight.settle();
    EXPECT_EQ(flight.value(var::Strobe), 1.0);
    EXPECT_EQ(flight.value(var::LandingLeft), 0.0);
    EXPECT_EQ(flight.value(var::NoseLight), 1.0);
    EXPECT_EQ(flight.value(var::Flaps), 0.0);
    EXPECT_EQ(flight.value(var::WeatherRadarSys), 1.0);  // OFF
    EXPECT_EQ(flight.value(var::PredictiveWindshear), 0.0);
    EXPECT_EQ(flight.value(var::XpdrOperation), 2.0);  // VATSIM policy: stays ON until the parking
    EXPECT_EQ(flight.value(var::TcasMode), 0.0);       // the TCAS to STBY after landing
    EXPECT_EQ(flight.value(var::ApuMaster), 1.0);
    EXPECT_EQ(flight.writes(var::ApuStart).size(), 2u);  // one click (press and release), twenty seconds after the master
    EXPECT_EQ(flight.value(var::NoseLight), 1.0);        // the taxi lights stay on until the after landing checklist
    EXPECT_EQ(flight.nextAction(), "AFTER LANDING checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:afterLandingChecklistComplete"));
    EXPECT_EQ(flight.nextAction(), "Taxi lights off");
    flight.press();
    flight.settle();
    EXPECT_EQ(flight.value(var::NoseLight), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 0.0);

    // parking: the parking brake brings the APU bleed when the APU is available
    flight.set(var::ApuAvail, 1);
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::Parking);
    flight.settle();
    EXPECT_EQ(flight.value(var::ApuBleed), 1.0);
    // the shutdown flow waits for the engines off and the beacon off
    EXPECT_EQ(flight.value(var::FuelPumps[0]), 1.0);
    flight.set(var::Engine1Combustion, 0);
    flight.set(var::Engine2Combustion, 0);
    flight.set(var::Engine1N2, 0);
    flight.set(var::Engine2N2, 0);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumps[0]), 1.0);  // the beacon is still on
    flight.set(var::Beacon, 0);
    flight.settle();
    for (const auto pump : var::FuelPumps) {
        EXPECT_EQ(flight.value(pump), 0.0);
    }
    EXPECT_EQ(flight.value(var::Signs), 0.0);
    EXPECT_EQ(flight.value(var::TcasMode), 0.0);
    EXPECT_EQ(flight.value(var::XpdrOperation), 0.0);  // VATSIM policy: STBY at the parking
    EXPECT_EQ(flight.nextAction(), "PARKING checklist");
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:parkingChecklistComplete"));
    if (lastFlight) {
        EXPECT_EQ(flight.phase(), FlightPhase::Securing);
        flight.settle();
        EXPECT_EQ(flight.value(var::Irs1), 0.0);
        EXPECT_EQ(flight.value(var::ApuMaster), 0.0);
        EXPECT_EQ(flight.value(var::SignsSmoking), 0.0);  // NO SMOKING off when securing
        EXPECT_EQ(flight.nextAction(), "SECURING THE AIRCRAFT checklist");
        flight.set(var::Signs, 0);
        flight.readChecklist();
        EXPECT_EQ(flight.phase(), FlightPhase::Idle);
    } else {
        EXPECT_EQ(flight.phase(), FlightPhase::Idle);
    }
}

TEST(A32xFlight, CompleteFlightEndsAtTheParkingWhenNotTheLastFlight) {
    completeFlight(false);
}

TEST(A32xFlight, CompleteFlightSecuresTheAircraftOnTheLastFlightOfTheDay) {
    completeFlight(true);
}

// --- controls ---------------------------------------------------------------------------------------------------------

TEST(A32xFlight, TheGearLeverIsTheFenixLVar) {
    const auto up = domain::flatten(a32x::controls::gearUp());
    ASSERT_EQ(up.size(), 1u);
    EXPECT_EQ(up[0].kind, domain::CockpitAction::Kind::SetVariable);
    EXPECT_EQ(up[0].name, "L:S_MIP_GEAR");
    EXPECT_EQ(up[0].value, 0.0);
    EXPECT_EQ(domain::flatten(a32x::controls::gearDown())[0].value, 1.0);
}

TEST(A32xFlight, ApuStartIsAClickOfTheStartButtonTwentySecondsAfterTheMaster) {
    const auto gestures = a32x::controls::apuStartClick();
    const auto actions = domain::flatten(gestures);
    ASSERT_EQ(actions.size(), 2u);  // press and release
    for (const auto& action : actions) {
        EXPECT_EQ(action.name, "L:S_OH_ELEC_APU_START");
        EXPECT_EQ(action.kind, domain::CockpitAction::Kind::StepVariable);
    }
    EXPECT_GE(gestures.front().pauseBeforeMs.value_or(0), 20000);
}

TEST(A32xFlight, TheApuStartComesTwentySecondsAfterTheMaster) {
    auto plan = domain::ActionPlan::of(a32x::controls::apuMasterAndStart(), 0, 1);
    const auto early = plan.takeDue(19000);
    ASSERT_EQ(early.size(), 1u);
    EXPECT_EQ(early[0].name, "L:S_OH_ELEC_APU_MASTER");
    const auto late = plan.takeDue(21000);
    ASSERT_FALSE(late.empty());
    EXPECT_EQ(late[0].name, "L:S_OH_ELEC_APU_START");
}

TEST(A32xFlight, ExtPwrIsAPressOfTheCounterAndNoSmokingASelectorPosition) {
    const auto ext = domain::flatten(a32x::controls::extPwrPress());
    ASSERT_EQ(ext.size(), 1u);
    EXPECT_EQ(ext[0].name, "L:S_OH_ELEC_EXT_PWR");
    EXPECT_EQ(ext[0].kind, domain::CockpitAction::Kind::StepVariable);
    const auto smoking = domain::flatten(a32x::controls::noSmokingAuto());
    ASSERT_EQ(smoking.size(), 1u);
    EXPECT_EQ(smoking[0].name, "L:S_OH_SIGNS_SMOKING");
    EXPECT_EQ(smoking[0].kind, domain::CockpitAction::Kind::SetVariable);
    EXPECT_EQ(smoking[0].value, 1.0);
}

// --- the preflight ------------------------------------------------------------------------------------------------------

TEST(A32xFlight, TheFirstOfficerPressesExtPwrOnlyWhenTheGroundPowerIsAvailable) {
    {
        Flight flight;
        flight.set(var::ExtPwrAvail, 1);
        flight.set(var::ExtPwrOn, 0);
        flight.set(var::ExtPwr, 4);
        ASSERT_TRUE(flight.crew().startFlight(0));
        flight.run(40000);
        EXPECT_EQ(flight.writes(var::ExtPwr), std::vector<double>{5.0});
    }
    {
        Flight flight;  // no ground power
        flight.set(var::ExtPwrAvail, 0);
        flight.set(var::ExtPwrOn, 0);
        flight.set(var::ExtPwr, 0);
        ASSERT_TRUE(flight.crew().startFlight(0));
        flight.run(40000);
        EXPECT_TRUE(flight.writes(var::ExtPwr).empty());
    }
    {
        Flight flight;  // already supplying the aircraft: a press would disconnect it
        flight.set(var::ExtPwrAvail, 1);
        flight.set(var::ExtPwrOn, 1);
        flight.set(var::ExtPwr, 1);
        ASSERT_TRUE(flight.crew().startFlight(0));
        flight.run(40000);
        EXPECT_TRUE(flight.writes(var::ExtPwr).empty());
    }
}

TEST(A32xFlight, TheFirstOfficerNeverStartsTheApuInThePreflight) {
    Flight flight;
    flight.set(var::ExtPwrAvail, 1);
    ASSERT_TRUE(flight.crew().startFlight(0));
    skipPreflight(flight);
    EXPECT_TRUE(flight.writes(var::ApuMaster).empty());
    EXPECT_TRUE(flight.writes(var::ApuStart).empty());
    EXPECT_TRUE(flight.writes(var::ApuBleed).empty());
}

TEST(A32xFlight, TheAfterStartFlowSwitchesTheApuOffOnlyWhenTheCaptainStartedIt) {
    for (const bool started : {false, true}) {
        Flight flight;
        readyOnTheRamp(flight);
        flight.set(var::ApuMaster, started ? 1 : 0);
        flight.set(var::ApuBleed, started ? 1 : 0);
        flight.set(var::Signs, 1);
        flight.set(var::OnGround, 1);
        flight.readChecklist();
        flight.settle();
        flight.readChecklist();
        startEngines(flight);
        flight.settle();
        EXPECT_EQ(flight.value(var::ApuMaster), 0.0);
        EXPECT_EQ(flight.value(var::ApuBleed), 0.0);
        EXPECT_EQ(flight.writes(var::ApuMaster).size(), started ? 1u : 0u);
    }
}

TEST(A32xFlight, NoSmokingGoesToAutoAndTheSeatBeltsAreLeftToTheCaptain) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    skipPreflight(flight);
    EXPECT_EQ(flight.value(var::SignsSmoking), 1.0);
    EXPECT_EQ(flight.writes(var::SignsSmoking), std::vector<double>{1.0});
    EXPECT_TRUE(flight.writes(var::Signs).empty());
    EXPECT_EQ(flight.value(var::Signs), 0.0);
}

TEST(A32xFlight, NoSmokingAlreadyAtAutoIsLeftAlone) {
    Flight flight;
    flight.set(var::SignsSmoking, 1);
    ASSERT_TRUE(flight.crew().startFlight(0));
    skipPreflight(flight);
    EXPECT_TRUE(flight.writes(var::SignsSmoking).empty());
}

TEST(A32xFlight, TheDoorsAreArmedOnlyInTheLastMinuteOfTheThirtyMinutePreparation) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    EXPECT_EQ(flight.crew().preflightDurationMs(), 30 * 60 * 1000);
    flight.run(5 * 60 * 1000);
    EXPECT_TRUE(flight.crew().state().isFlowDone(a32x::flow::CockpitPreparation));
    EXPECT_FALSE(flight.said("PA:attendantDoorsArm"));
    flight.run(23 * 60 * 1000);  // 28 minutes: two minutes left
    EXPECT_FALSE(flight.said("PA:attendantDoorsArm"));
    flight.run(50 * 1000);  // 28:50: 70 s left
    EXPECT_FALSE(flight.said("PA:attendantDoorsArm"));
    flight.run(20 * 1000);  // 29:10: 50 s left
    EXPECT_TRUE(flight.said("PA:attendantDoorsArm"));
}

TEST(A32xFlight, TheCabinEventsComeAtTheTimesOfTheThirtyMinutePreparation) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.run(299 * 1000);  // cabin ready at 5:00, like the 737
    EXPECT_FALSE(flight.said("PF:boardingApproved"));
    flight.run(6 * 1000);
    EXPECT_TRUE(flight.said("PF:boardingApproved"));
    flight.run((19 * 60 + 55) * 1000 - 305 * 1000);  // 19:55, boarding announcement at 20:00
    EXPECT_FALSE(flight.said("PA:attendantBoardingWelcome"));
    flight.run(10 * 1000);
    EXPECT_TRUE(flight.said("PA:attendantBoardingWelcome"));
}

TEST(A32xFlight, LandingLightsRetractAreSwitchesAtZero) {
    const auto actions = domain::flatten(a32x::controls::landingLightsRetract());
    ASSERT_EQ(actions.size(), 2u);
    EXPECT_EQ(actions[0].value, 0.0);
    EXPECT_EQ(actions[1].value, 0.0);
}

TEST(A32xFlight, TakeoffSpeedsAreTheBriefedOnesThenTheMcduOnes) {
    Flight flight;
    flight.set(var::PerfV1, 138);
    domain::VariableSnapshot aircraft;
    EXPECT_FALSE(a32x::state::v1(aircraft).has_value());
    aircraft.set(var::PerfV1, 138);
    aircraft.set(var::PerfVr, 0);  // not entered
    EXPECT_EQ(a32x::state::v1(aircraft), 138.0);
    EXPECT_FALSE(a32x::state::vr(aircraft).has_value());
    aircraft.set(domain::briefingVariable(domain::BriefingKind::Takeoff, "v1"), 141);
    EXPECT_EQ(a32x::state::v1(aircraft), 141.0);
}

// --- engine start (the user's) ----------------------------------------------------------------------------------------

TEST(A32xFlight, TheFlowGoesOnOnlyOnceBothEnginesAreStable) {
    Flight flight;
    readyOnTheRamp(flight);
    flight.set(var::EngineMode, 2);
    flight.set(var::EngineMaster2, 1);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::EngineStart);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::Engine2N2, 60);
    flight.set(var::EngineMaster1, 1);
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine1N2, 52);  // the start valve is not closed yet
    flight.run(2000);
    EXPECT_EQ(flight.phase(), FlightPhase::EngineStart);
    flight.set(var::Engine1N2, 58);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::AfterStart);
}

TEST(A32xFlight, AfterStartLeavesTheFlapsAloneWithoutABriefedConfiguration) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    skipPreflight(flight);
    startEngines(flight);
    flight.settle();
    EXPECT_EQ(flight.value(var::EngineMode), 1.0);
    EXPECT_EQ(flight.value(var::Speedbrake), 0.0);
    EXPECT_TRUE(flight.writes(var::Flaps).empty());
}

/** After start with the departure briefed with this anti-ice ("" is not briefed) and the switches as they are given */
void afterStartWithAntiIce(Flight& flight, const char* briefed, double engines, double wing) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, briefed[0] == '\0'
                                                    ? domain::BriefingValues{{"conf", "2"}}
                                                    : domain::BriefingValues{{"conf", "2"}, {"antiIce", briefed}});
    skipPreflight(flight);
    flight.set(var::Engine1AntiIce, engines);
    flight.set(var::Engine2AntiIce, engines);
    flight.set(var::WingAntiIce, wing);
    startEngines(flight);
    flight.settle();
    ASSERT_EQ(flight.phase(), FlightPhase::AfterStart);
}

TEST(A32xFlight, TheAfterStartFlowSetsTheBriefedAntiIce) {
    struct Case {
        const char* briefed;
        double engines;
        double wing;
    };
    // the switches start off, but also on (the captain switched them) and the briefed value wins
    for (const auto& c : {Case{"ENG+WING", 1, 1}, Case{"ENG", 1, 0}, Case{"OFF", 0, 0}, Case{"", 0, 0}}) {
        for (const double start : {0.0, 1.0}) {
            Flight flight;
            afterStartWithAntiIce(flight, c.briefed, start, start);
            EXPECT_EQ(flight.value(var::Engine1AntiIce), c.engines) << c.briefed << " from " << start;
            EXPECT_EQ(flight.value(var::Engine2AntiIce), c.engines) << c.briefed << " from " << start;
            EXPECT_EQ(flight.value(var::WingAntiIce), c.wing) << c.briefed << " from " << start;
        }
    }
}

TEST(A32xFlight, TheAfterStartFlowLeavesTheAntiIceAloneWhenItAlreadyIsAsBriefed) {
    Flight flight;
    afterStartWithAntiIce(flight, "ENG", 1, 0);
    EXPECT_TRUE(flight.writes(var::Engine1AntiIce).empty());
    EXPECT_TRUE(flight.writes(var::Engine2AntiIce).empty());
    EXPECT_TRUE(flight.writes(var::WingAntiIce).empty());
}

TEST(A32xFlight, TheAfterStartChecklistAnswersTheAntiIceAsItIs) {
    for (const auto& [briefed, answer] : {std::pair<const char*, const char*>{"ENG+WING", "respEnginesAndWingsOn"},
                                          {"ENG", "respEnginesOn"},
                                          {"OFF", "respOff"}}) {
        Flight flight;
        afterStartWithAntiIce(flight, briefed, 0, 0);
        ASSERT_EQ(flight.nextAction(), "AFTER START checklist");
        flight.readChecklist();
        EXPECT_TRUE(flight.said(std::string("PM:") + answer) || flight.said(std::string("PF:") + answer)) << briefed;
    }
}

// --- takeoff ----------------------------------------------------------------------------------------------------------

TEST(A32xFlight, ThrustSetNeedsTheLeversAtTheFlexOrTogaDetent) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    ASSERT_EQ(flight.phase(), FlightPhase::Takeoff);
    flight.set(var::ThrottleLeft, 3);  // CL
    flight.set(var::ThrottleRight, 3);
    takeoffRoll(flight, 60);
    EXPECT_FALSE(flight.said("PM:thrustSet"));
    flight.set(var::ThrottleLeft, 5);  // TOGA
    flight.set(var::ThrottleRight, 5);
    takeoffRoll(flight, 62);
    EXPECT_FALSE(flight.said("PM:thrustSet"));  // the FMA is not announced yet
    EXPECT_EQ(flight.nextAction(), "FMA call (MAN TOGA)");
    flight.press();
    EXPECT_TRUE(flight.said("PF:fmaManTogaSrsRunway"));
    EXPECT_FALSE(flight.said("PF:fmaManFlexSrsRunway"));
    EXPECT_TRUE(flight.said("PM:thrustSet"));
    EXPECT_EQ(flight.count("PM:thrustSet"), 1);
}

TEST(A32xFlight, TheFmaCallFollowsTheDetentOfTheLevers) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    ASSERT_EQ(flight.phase(), FlightPhase::Takeoff);
    // the levers are still at idle: nothing to announce yet, the button does nothing
    takeoffRoll(flight, 10);
    flight.press();
    EXPECT_FALSE(flight.said("PF:fmaManFlexSrsRunway"));
    EXPECT_FALSE(flight.said("PF:fmaManTogaSrsRunway"));
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "FMA call (MAN FLEX)");
    flight.press();
    EXPECT_TRUE(flight.said("PF:fmaManFlexSrsRunway"));
    EXPECT_FALSE(flight.said("PF:fmaManTogaSrsRunway"));
}

TEST(A32xFlight, ThrustSetIsSkippedWhenTheFmaIsNeverAnnounced) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 5);
    flight.set(var::ThrottleRight, 5);
    takeoffRoll(flight, 50);
    takeoffRoll(flight, 90);
    EXPECT_FALSE(flight.said("PM:thrustSet"));
    EXPECT_FALSE(flight.said("PF:fmaManTogaSrsRunway"));
    takeoffRoll(flight, 101);
    EXPECT_TRUE(flight.said("PM:oneHundredKnots"));
}

TEST(A32xFlight, ThrustSetIsSkippedFromEightyKnots) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 85);
    EXPECT_FALSE(flight.said("PM:thrustSet"));
    takeoffRoll(flight, 101);
    EXPECT_TRUE(flight.said("PM:oneHundredKnots"));
}

TEST(A32xFlight, V1AndRotateAreOneCallWhenVrIsWithinThreeKnotsOfV1) {
    Flight flight;
    takeoffReady(flight, {{"conf", "2"}, {"v1", "140"}, {"vr", "142"}});
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 141);
    EXPECT_TRUE(flight.said("PM:v1Rotate"));
    EXPECT_FALSE(flight.said("PM:v1"));
    EXPECT_FALSE(flight.said("PM:rotate"));
}

TEST(A32xFlight, BriefedSpeedsTakePrecedenceOverTheMcduOnes) {
    Flight flight;
    takeoffReady(flight, {{"conf", "2"}, {"v1", "130"}, {"vr", "136"}});
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 131);
    EXPECT_TRUE(flight.said("PM:v1"));
    takeoffRoll(flight, 137);
    EXPECT_TRUE(flight.said("PM:rotate"));
}

TEST(A32xFlight, WithoutSpeedsThereIsNoV1NorRotateCall) {
    Flight flight;
    takeoffReady(flight);
    flight.set(var::PerfV1, 0);
    flight.set(var::PerfVr, 0);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 150);
    EXPECT_FALSE(flight.said("PM:v1"));
    EXPECT_FALSE(flight.said("PM:rotate"));
    EXPECT_FALSE(flight.said("PM:v1Rotate"));
    EXPECT_TRUE(flight.said("PM:oneHundredKnots"));
}

TEST(A32xFlight, PositiveClimbNeedsAClimbAndSomeHeight) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 150);
    flight.set(var::OnGround, 0);
    flight.set(var::RadioAltitude, 5);
    flight.set(var::VerticalSpeed, 800);
    flight.run(500);
    EXPECT_FALSE(flight.said("PM:positiveClimb"));
    flight.set(var::RadioAltitude, 30);
    flight.set(var::VerticalSpeed, -100);
    flight.run(500);
    EXPECT_FALSE(flight.said("PM:positiveClimb"));
    flight.set(var::VerticalSpeed, 900);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:positiveClimb"));
}

TEST(A32xFlight, Conf1PlusFHasNoFlapsOneOrderOnlyFlapsZero) {
    Flight flight;
    takeoffReady(flight, {{"conf", "1"}});
    flight.set(var::Flaps, 1);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 150);
    liftOff(flight);
    flight.press();  // gear up
    flight.set(var::RadioAltitude, 900);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Flaps 0");
}

TEST(A32xFlight, Conf3RetractsOneStepAtATime) {
    Flight flight;
    takeoffReady(flight, {{"conf", "3"}});
    flight.set(var::Flaps, 3);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 150);
    liftOff(flight);
    flight.press();
    flight.set(var::RadioAltitude, 900);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Flaps 2");
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 2.0);
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
}

TEST(A32xFlight, FlapsAreNotRetractedBelowFourHundredFeet) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 150);
    liftOff(flight);
    flight.press();  // gear up
    flight.set(var::RadioAltitude, 200);
    flight.run(500);
    flight.press();  // flaps one: too low
    EXPECT_EQ(flight.value(var::Flaps), 2.0);
}

TEST(A32xFlight, TheSecondaryButtonRejectsTheTakeoffBeforeV1) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    ASSERT_EQ(flight.phase(), FlightPhase::Takeoff);
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 90);
    flight.press(domain::CrewInput::Secondary);
    EXPECT_TRUE(flight.said("PF:stop"));
    flight.set(var::ThrottleLeft, 1);
    flight.set(var::ThrottleRight, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::IndicatedAirspeed, 20);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::Taxi);
    // the line-up and the below the line checklist are done again
    flight.set(var::ThrottleLeft, 2);
    flight.set(var::ThrottleRight, 2);
    EXPECT_EQ(flight.nextAction(), "Line-up");
}

TEST(A32xFlight, NoRejectAfterV1) {
    Flight flight;
    takeoffReady(flight);
    flight.readChecklist();
    lineUp(flight);
    flight.readChecklist();
    flight.press();
    flight.set(var::ThrottleLeft, 4);
    flight.set(var::ThrottleRight, 4);
    takeoffRoll(flight, 142);
    flight.press(domain::CrewInput::Secondary);
    EXPECT_FALSE(flight.said("PF:stop"));
}

// --- approach and go-around -------------------------------------------------------------------------------------------

TEST(A32xFlight, FlapsOrdersWaitForTheirSpeed) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::IndicatedAltitude, 3000);
    flight.set(var::RadioAltitude, 2500);
    flight.set(var::VerticalSpeed, -700);
    flight.set(var::IndicatedAirspeed, 235);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    EXPECT_TRUE(flight.said("PM:checkSpeed"));
    EXPECT_EQ(flight.value(var::Flaps), 0.0);
    flight.set(var::IndicatedAirspeed, 225);
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 1.0);
}

TEST(A32xFlight, ConfFullIsTheDefaultLandingConfiguration) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::RadioAltitude, 2500);
    flight.set(var::VerticalSpeed, -700);
    flight.set(var::IndicatedAirspeed, 170);
    flight.set(var::Flaps, 3);
    flight.set(var::GearPosition, 1);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Full flaps");
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 4.0);
}

TEST(A32xFlight, GoAroundRetractsOneStepThenGearUpAndFlapsOneThenZero) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::GearPosition, 1);
    flight.set(var::Flaps, 4);
    flight.set(var::RadioAltitude, 300);
    flight.set(var::VerticalSpeed, -700);
    flight.run(500);
    // TOGA and a climb: go-around
    flight.set(var::ThrottleLeft, 5);
    flight.set(var::ThrottleRight, 5);
    flight.set(var::VerticalSpeed, 1500);
    flight.run(500);
    ASSERT_EQ(flight.phase(), FlightPhase::GoAround);
    EXPECT_EQ(flight.nextAction(), "Go around, flaps");
    flight.press();
    EXPECT_TRUE(flight.said("PF:goAroundFlaps"));
    EXPECT_EQ(flight.value(var::Flaps), 3.0);
    EXPECT_TRUE(flight.said("PM:flapsThree"));
    flight.set(var::RadioAltitude, 80);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:positiveClimb"));
    EXPECT_EQ(flight.nextAction(), "Gear up");
    flight.press();
    EXPECT_EQ(flight.value(var::GearLever), 0.0);
    flight.set(var::GearPosition, 0);
    flight.set(var::RadioAltitude, 1200);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 1.0);  // no stop at flaps 2
    flight.press();
    flight.run(2000);
    EXPECT_EQ(flight.value(var::Flaps), 0.0);
    EXPECT_EQ(flight.value(var::Speedbrake), 1.0);
    EXPECT_EQ(flight.phase(), FlightPhase::Climb);
}

// --- monitors ---------------------------------------------------------------------------------------------------------

namespace {

/** A landing at the touchdown: in the landing phase, on the ground at 130 kt */
void touchDown(Flight& flight) {
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::RadioAltitude, 0);
    flight.set(var::GroundSpeed, 130);
    flight.set(var::IndicatedAirspeed, 130);
    flight.set(var::ThrottleLeft, 2);
    flight.set(var::ThrottleRight, 2);
    flight.run(500);
}

}  // namespace

TEST(A32xFlight, NoSpoilersNoReverseAndNoDecelAreCalledWhenTheyDoNotCome) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    touchDown(flight);
    flight.run(1000);
    EXPECT_FALSE(flight.said("PM:noSpoilers"));
    flight.run(3000);
    EXPECT_TRUE(flight.said("PM:noSpoilers"));
    // the levers were never put in the reverse range: nothing to say about the reverse
    flight.run(4000);
    EXPECT_FALSE(flight.said("PM:noReverse"));
    EXPECT_TRUE(flight.said("PM:noDecel"));
}

TEST(A32xFlight, NoReverseIsCalledWhenTheLeversAreInReverseWithoutDeployedReversers) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    touchDown(flight);
    flight.set(var::ThrottleLeft, 1);
    flight.set(var::ThrottleRight, 1);
    flight.run(2000);
    EXPECT_FALSE(flight.said("PM:noReverse"));
    flight.run(1500);
    EXPECT_TRUE(flight.said("PM:noReverse"));
    EXPECT_FALSE(flight.said("PM:reverseGreen"));
}

TEST(A32xFlight, SpoilersAreSeenOnTheHandleToo) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    touchDown(flight);
    flight.set(var::Speedbrake, 3);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:spoilers"));
}

TEST(A32xFlight, DecelIsCalledFromAboutOneAndAHalfMetresPerSecondSquared) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    touchDown(flight);
    double speed = 130;
    for (int i = 0; i < 3; ++i) {
        speed -= 1.5;  // 1.5 kt/s is not enough
        flight.set(var::GroundSpeed, speed);
        flight.run(1000);
    }
    EXPECT_FALSE(flight.said("PM:decel"));
    for (int i = 0; i < 2; ++i) {
        speed -= 4;
        flight.set(var::GroundSpeed, speed);
        flight.run(1000);
    }
    EXPECT_TRUE(flight.said("PM:decel"));
    EXPECT_FALSE(flight.said("PM:noDecel"));
}

TEST(A32xFlight, PitchAndBankCallsComeOnceBelowOneHundredFeet) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::RadioAltitude, 400);
    flight.set(var::Pitch, 12);
    flight.set(var::Bank, 9);
    flight.set(var::VerticalSpeed, -700);
    flight.run(500);
    EXPECT_FALSE(flight.said("PM:pitchPitch"));  // too high
    flight.set(var::RadioAltitude, 90);
    flight.run(500);
    EXPECT_EQ(flight.count("PM:pitchPitch"), 1);
    EXPECT_EQ(flight.count("PM:bankBank"), 1);
    flight.run(2000);
    EXPECT_EQ(flight.count("PM:pitchPitch"), 1);
    EXPECT_EQ(flight.count("PM:bankBank"), 1);
}

TEST(A32xFlight, PitchAndBankWithinTheLimitsAreSilent) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::RadioAltitude, 50);
    flight.set(var::Pitch, 5);
    flight.set(var::Bank, 3);
    flight.set(var::VerticalSpeed, -700);
    flight.run(500);
    EXPECT_FALSE(flight.said("PM:pitchPitch"));
    EXPECT_FALSE(flight.said("PM:bankBank"));
}

TEST(A32xFlight, TenThousandFeetIsCalledOnceWhenTheAltitudeHoversAroundIt) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Climb);
    flight.set(var::OnGround, 0);
    flight.set(var::IndicatedAltitude, 9800);
    flight.set(var::VerticalSpeed, 1000);
    flight.run(500);
    for (double altitude : {10100.0, 9900.0, 10100.0, 9950.0, 10150.0}) {
        flight.set(var::IndicatedAltitude, altitude);
        flight.run(500);
    }
    EXPECT_EQ(flight.count("PM:tenThousandFeet"), 1);
}

TEST(A32xFlight, TheAircraftsOwnCallsAreNeverRepeated) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::VerticalSpeed, -700);
    for (double height : {1000.0, 500.0, 100.0, 50.0, 20.0}) {
        flight.set(var::RadioAltitude, height);
        flight.run(500);
    }
    for (const auto& phrase : {"PM:oneThousand", "PM:minimum", "PM:retard", "PM:hundredAbove", "PM:fiveHundred"}) {
        EXPECT_FALSE(flight.said(phrase)) << phrase;
    }
}

// --- flight control check ---------------------------------------------------------------------------------------------

namespace {

std::vector<std::string> checkSays(a32x::A32xFlightControlCheck& check, Flight& flight, domain::VariableSnapshot& aircraft,
                                   std::string_view axis, double value) {
    aircraft.set(axis, value);
    std::vector<std::string> phrases;
    for (const auto& utterance : check.update({0, aircraft, flight.crew().state()}).speech) {
        phrases.push_back(utterance.phrase);
    }
    return phrases;
}

}  // namespace

TEST(A32xFlight, FlightControlCheckCallsTheSidestickAndTheRudderInTheAirbusWords) {
    Flight flight;
    domain::VariableSnapshot aircraft;
    a32x::A32xFlightControlCheck check;
    const auto started = check.start();
    ASSERT_EQ(started.speech.size(), 2u);
    EXPECT_EQ(started.speech.front().phrase, "flightControlCheck");
    EXPECT_EQ(started.speech.back().phrase, "ready");  // the first officer is ready before the controls move
    using Phrases = std::vector<std::string>;
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, 0.5), Phrases{});
    // the stick aft (positive) is "full up": the sign was inverted until 1.0.1
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, 0.95), Phrases{"fullUp"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, -0.95), Phrases{"fullDown"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, 0.02), Phrases{"neutral"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, -0.95), Phrases{"fullLeft"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, 0.95), Phrases{"fullRight"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, 0.0), Phrases{"neutral"});
    EXPECT_TRUE(check.running());
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.6), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, -0.72), Phrases{"fullLeft"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.72), Phrases{"fullRight"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.15), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.08), Phrases{"neutral"});
    EXPECT_TRUE(check.done());
    EXPECT_FALSE(check.running());
}

TEST(A32xFlight, FlightControlCheckCallsTheElevatorTooAndNeedsAllThreeAxes) {
    Flight flight;
    domain::VariableSnapshot aircraft;
    a32x::A32xFlightControlCheck check;
    check.start();
    using Phrases = std::vector<std::string>;
    // the sidestick pitch is the stick input, the elevator the surface: either is enough
    EXPECT_EQ(checkSays(check, flight, aircraft, var::SidestickPitch, 0.95), Phrases{"fullUp"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::SidestickPitch, -0.95), Phrases{"fullDown"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::SidestickPitch, 0.0), Phrases{"neutral"});
    EXPECT_TRUE(check.running());  // roll and rudder still to do
    EXPECT_EQ(checkSays(check, flight, aircraft, var::SidestickRoll, -0.95), Phrases{"fullLeft"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::SidestickRoll, 0.95), Phrases{"fullRight"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::SidestickRoll, 0.0), Phrases{"neutral"});
    EXPECT_TRUE(check.running());  // the rudder is still to do
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, -0.9), Phrases{"fullLeft"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.9), Phrases{"fullRight"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.0), Phrases{"neutral"});
    EXPECT_TRUE(check.done());
}

TEST(A32xFlight, FlightControlCheckExpectsTheInputsInOrderAndIgnoresTheOthers) {
    Flight flight;
    domain::VariableSnapshot aircraft;
    a32x::A32xFlightControlCheck check;
    check.start();
    using Phrases = std::vector<std::string>;
    // the rudder and the ailerons before the elevator: nothing is called
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, -0.9), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.0), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, -0.95), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, 0.0), Phrases{});
    // the elevator down first is not the expected stop either (up comes first)
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, -0.95), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, 0.95), Phrases{"fullUp"});
    // the ailerons while the elevator is not done: ignored
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, -0.95), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, 0.0), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, -0.95), Phrases{"fullDown"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::ElevatorPosition, 0.0), Phrases{"neutral"});
    // the ailerons: right first is ignored, then left, right, neutral
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, 0.95), Phrases{});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, -0.95), Phrases{"fullLeft"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, 0.95), Phrases{"fullRight"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::AileronPosition, 0.0), Phrases{"neutral"});
    EXPECT_TRUE(check.running());
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, -0.9), Phrases{"fullLeft"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.9), Phrases{"fullRight"});
    EXPECT_EQ(checkSays(check, flight, aircraft, var::RudderPosition, 0.0), Phrases{"neutral"});
    EXPECT_TRUE(check.done());
}

TEST(A32xFlight, FlightControlCheckCanBeSkippedAndStartedAgain) {
    a32x::A32xFlightControlCheck check;
    check.start();
    check.skip();
    EXPECT_TRUE(check.done());
    check.reset();
    EXPECT_FALSE(check.done());
    EXPECT_FALSE(check.running());
}

// --- checklists ---------------------------------------------------------------------------------------------------------

TEST(A32xFlight, TheChecklistsAreTheAirbusSopOnes) {
    const auto lists = a32x::normalChecklists();
    const std::vector<std::pair<std::string, std::string>> expected = {
        {a32x::checklist::CockpitPreparation, "cockpitPreparationChecklist"},
        {a32x::checklist::BeforeStart, "beforeStartChecklist"},
        {a32x::checklist::AfterStart, "afterStartChecklist"},
        {a32x::checklist::Taxi, "taxiChecklist"},
        {a32x::checklist::LineUp, "lineUpChecklist"},
        {a32x::checklist::Approach, "approachChecklist"},
        {a32x::checklist::Landing, "landingChecklist"},
        {a32x::checklist::AfterLanding, "afterLandingChecklist"},
        {a32x::checklist::Parking, "parkingChecklist"},
        {a32x::checklist::Securing, "securingTheAircraftChecklist"},
    };
    ASSERT_EQ(lists.size(), expected.size());
    for (const auto& [id, request] : expected) {
        const auto it = std::find_if(lists.begin(), lists.end(), [&id](const auto& list) { return list.id == id; });
        ASSERT_NE(it, lists.end()) << id;
        EXPECT_FALSE(it->items.empty()) << id;
        EXPECT_EQ(it->request, request) << id;
        EXPECT_EQ(it->complete, request + "Complete") << id;
    }
    const auto items = [&lists](const std::string& id) {
        std::vector<std::string> names;
        for (const auto& list : lists) {
            if (list.id == id) {
                for (const auto& item : list.items) {
                    names.push_back(item.name);
                }
            }
        }
        return names;
    };
    EXPECT_EQ(items(a32x::checklist::AfterLanding).size(), 1u);  // RADAR & PRED W/S
    EXPECT_EQ(items(a32x::checklist::CockpitPreparation).size(), 5u);
    EXPECT_EQ(items(a32x::checklist::BeforeStart).size(), 6u);
    EXPECT_EQ(items(a32x::checklist::AfterStart).size(), 4u);
    EXPECT_EQ(items(a32x::checklist::Taxi).size(), 6u);
    EXPECT_EQ(items(a32x::checklist::LineUp).size(), 4u);
    EXPECT_EQ(items(a32x::checklist::Approach).size(), 5u);
    EXPECT_EQ(items(a32x::checklist::Landing).size(), 3u);
    EXPECT_EQ(items(a32x::checklist::Parking).size(), 7u);
    EXPECT_EQ(items(a32x::checklist::Securing).size(), 5u);
}

TEST(A32xFlight, TheTaxiChecklistIsOfferedOnlyAfterTheBrakeCheckAndTheFlightControlCheck) {
    Flight flight;
    afterStart(flight);
    flight.readChecklist();  // after start checklist
    flight.set(var::GroundSpeed, 10);
    flight.run(1000);
    EXPECT_EQ(flight.nextAction(), "Brake check");
    flight.press();
    flight.set(var::BrakeLeft, 0.5);
    flight.set(var::BrakeRight, 0.5);
    flight.run(300);
    EXPECT_EQ(flight.nextAction(), "Flight control check");
    flight.press();
    EXPECT_NE(flight.nextAction(), "TAXI checklist");  // the flight control check is running
    flight.press(domain::CrewInput::Secondary);  // ended by the pilot flying
    EXPECT_EQ(flight.nextAction(), "TAXI checklist");
    flight.set(var::Flaps, 2);
    flight.set(var::WeatherRadarSys, 0);
    flight.set(var::PredictiveWindshear, 1);
    flight.readChecklist();
    EXPECT_EQ(flight.nextAction(), "Line-up");
    flight.press();
    flight.settle();
    EXPECT_EQ(flight.nextAction(), "LINE-UP checklist");
}

TEST(A32xFlight, TheBrakeCheckNeedsBothPedalsPressedAShortPress) {
    a32x::A32xBrakeCheck check;
    domain::VariableSnapshot aircraft;
    Flight flight;
    EXPECT_EQ(check.start().speech.front().phrase, "brakeCheck");
    const auto updateWith = [&](double left, double right) {
        aircraft.set(var::BrakeLeft, left);
        aircraft.set(var::BrakeRight, right);
        std::vector<std::string> phrases;
        for (const auto& utterance : check.update({0, aircraft, flight.crew().state()}).speech) {
            phrases.push_back(utterance.phrase);
        }
        return phrases;
    };
    using Phrases = std::vector<std::string>;
    EXPECT_EQ(updateWith(0.02, 0.02), Phrases{});  // pedal noise, not a press
    EXPECT_EQ(updateWith(0.6, 0.02), Phrases{});
    EXPECT_TRUE(check.running());
    EXPECT_EQ(updateWith(0.0, 0.25), Phrases{"pressureZero"});  // each pedal at some moment, not together
    EXPECT_TRUE(check.done());
    EXPECT_FALSE(check.running());
    check.reset();
    EXPECT_FALSE(check.done());
}

TEST(A32xFlight, TheBrakeCheckSucceedsWithAShortPressOfTwentyFivePercentOnAnyOfTheVariablesAndScales) {
    struct Reading {
        std::string_view left;
        std::string_view right;
        double value;
        const char* what;
    };
    const Reading readings[] = {
        {var::BrakeLeft, var::BrakeRight, 0.25, "stock position 0..1"},
        {var::BrakeLeftEx1, var::BrakeRightEx1, 0.25, "stock position EX1"},
        {var::FenixBrakeLeft, var::FenixBrakeRight, 0.25, "Fenix 0..1"},
        {var::FenixBrakeLeft, var::FenixBrakeRight, 25.0, "Fenix 0..100"},
        {var::FenixBrakeLeft, var::FenixBrakeRight, 4096.0, "Fenix 0..16383"},
        {var::FenixBrakeLeft, var::FenixBrakeRight, 8192.0, "Fenix 0..32767"},
    };
    for (const auto& reading : readings) {
        SCOPED_TRACE(reading.what);
        a32x::A32xBrakeCheck check;
        domain::VariableSnapshot aircraft;
        Flight flight;
        check.start();
        aircraft.set(reading.left, reading.value);
        aircraft.set(reading.right, reading.value);
        const auto output = check.update({0, aircraft, flight.crew().state()});
        ASSERT_EQ(output.speech.size(), 1u);
        EXPECT_EQ(output.speech.front().phrase, "pressureZero");
        EXPECT_TRUE(check.done());
        // what the pedals read goes to the log once, to learn the real scale of the variables
        const auto note = check.takeNote();
        EXPECT_NE(note.find("Brake check done by the pedals"), std::string::npos) << note;
        EXPECT_NE(note.find("UNVERIFIED"), std::string::npos);
        EXPECT_TRUE(check.takeNote().empty());
    }
}

TEST(A32xFlight, TheBrakeCheckCountsALightPressOfTheStockPositionWhichRisesSlowly) {
    // the real readings of a light press (10 to 30 percent of the pedal) are small: the check must not need 0.15 any more
    a32x::A32xBrakeCheck check;
    domain::VariableSnapshot aircraft;
    Flight flight;
    check.start();
    aircraft.set(var::BrakeLeft, 0.0);
    aircraft.set(var::BrakeRight, 0.0);
    aircraft.set(var::FenixBrakeLeft, 0.0);  // the Fenix input stays at zero in the logs
    aircraft.set(var::FenixBrakeRight, 0.0);
    EXPECT_TRUE(check.update({0, aircraft, flight.crew().state()}).speech.empty());
    aircraft.set(var::BrakeLeft, 0.05);
    aircraft.set(var::BrakeRight, 0.04);
    const auto output = check.update({200, aircraft, flight.crew().state()});
    ASSERT_EQ(output.speech.size(), 1u);
    EXPECT_EQ(output.speech.front().phrase, "pressureZero");
}

TEST(A32xFlight, TheBrakeCheckAcceptsAClearDecelerationWhenThePedalsShowNothing) {
    a32x::A32xBrakeCheck check;
    domain::VariableSnapshot aircraft;
    Flight flight;
    check.start();
    domain::TimeMs now = 0;
    const auto update = [&](double speed) {
        aircraft.set(var::GroundSpeed, speed);
        now += 200;
        return check.update({now, aircraft, flight.crew().state()}).speech.size();
    };
    // the taxi speed drifts down slowly (idle drag): not braking
    for (double speed = 14.0; speed > 10.0; speed -= 0.1) {
        EXPECT_EQ(update(speed), 0u) << speed;
    }
    EXPECT_TRUE(check.running());
    // 12 knots lost in a second: braked
    EXPECT_EQ(update(9.0), 0u);
    EXPECT_EQ(update(2.0), 1u);
    EXPECT_TRUE(check.done());
    EXPECT_NE(check.takeNote().find("deceleration"), std::string::npos);
}

TEST(A32xFlight, TheBrakeCheckEndsWithAShortPressAndTheTaxiChecklistFollowsAtOnce) {
    Flight flight;
    afterStart(flight);
    flight.readChecklist();  // after start checklist
    flightControlCheck(flight);
    flight.set(var::Flaps, 2);
    flight.set(var::WeatherRadarSys, 0);
    flight.set(var::PredictiveWindshear, 1);
    flight.set(var::GroundSpeed, 10);  // moving: the brake check is offered, it does not wait for a stop
    flight.run(1000);
    ASSERT_EQ(flight.nextAction(), "Brake check");
    flight.press();
    EXPECT_EQ(flight.spoken().back(), "PF:brakeCheck");
    // a short press of both pedals, 25 percent, one after the other, released at once; still moving
    flight.set(var::BrakeLeft, 0.25);
    flight.run(200);
    flight.set(var::BrakeLeft, 0.0);
    flight.set(var::BrakeRight, 0.25);
    flight.run(200);
    flight.set(var::BrakeRight, 0.0);
    flight.run(300);
    EXPECT_TRUE(flight.said("PM:pressureZero"));
    EXPECT_TRUE(flight.crew().state().isCheckDone("brakeCheck"));
    EXPECT_EQ(flight.nextAction(), "TAXI checklist");
}

TEST(A32xFlight, TheCockpitPreparationChecklistIsOfferedDuringThePreparationOnceTheDepartureBriefingIsDone) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.run(500);
    // not before the briefing (nor while the first officer is still doing his flow)
    flight.brief(domain::BriefingKind::Takeoff, {{"conf", "2"}});
    EXPECT_FALSE(flight.crew().state().isFlowDone(a32x::flow::CockpitPreparation));
    EXPECT_NE(flight.nextAction(), "COCKPIT PREPARATION checklist");
    flight.run(60000);
    ASSERT_TRUE(flight.crew().state().isFlowDone(a32x::flow::CockpitPreparation));
    ASSERT_EQ(flight.phase(), FlightPhase::Preflight);  // the countdown is still running
    EXPECT_EQ(flight.nextAction(), "COCKPIT PREPARATION checklist");

    // done early: the phase change at the end of the countdown and the before start flow follow as ever
    flight.set(var::Signs, 1);
    flight.set(var::OnGround, 1);
    flight.readChecklist();
    EXPECT_TRUE(flight.said("PM:cockpitPreparationChecklistComplete"));
    EXPECT_TRUE(flight.crew().state().isChecklistDone(a32x::checklist::CockpitPreparation));
    EXPECT_NE(flight.nextAction(), "COCKPIT PREPARATION checklist");
    skipPreflight(flight);
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeStart);
    EXPECT_TRUE(flight.crew().state().isChecklistDone(a32x::checklist::CockpitPreparation));
    EXPECT_NE(flight.nextAction(), "COCKPIT PREPARATION checklist");
    EXPECT_FALSE(flight.crew().state().isFlowDone(a32x::flow::BeforeStart));
    flight.set(var::Beacon, 1);  // the push and start clearance
    flight.settle();
    EXPECT_TRUE(flight.crew().state().isFlowDone(a32x::flow::BeforeStart));
    EXPECT_EQ(flight.nextAction(), "BEFORE START checklist");
}

TEST(A32xFlight, TheCockpitPreparationChecklistIsNotOfferedDuringThePreparationWithoutTheDepartureBriefing) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.run(60000);
    ASSERT_EQ(flight.phase(), FlightPhase::Preflight);
    EXPECT_NE(flight.nextAction(), "COCKPIT PREPARATION checklist");
    // without the briefing it is offered when the countdown ends, as before
    skipPreflight(flight);
    ASSERT_EQ(flight.phase(), FlightPhase::BeforeStart);
    EXPECT_EQ(flight.nextAction(), "COCKPIT PREPARATION checklist");
}

TEST(A32xFlight, TheBrakeCheckIsOfferedWhenTheTaxiStartsAndNotBefore) {
    {
        Flight flight;
        afterStart(flight);  // released, stopped
        EXPECT_NE(flight.nextAction(), "Brake check");
        flight.set(var::GroundSpeed, 1);
        flight.run(500);
        EXPECT_NE(flight.nextAction(), "Brake check");
        flight.set(var::GroundSpeed, 5);
        flight.run(500);
        EXPECT_EQ(flight.nextAction(), "Brake check");
        flight.set(var::ParkingBrake, 1);
        flight.run(500);
        EXPECT_NE(flight.nextAction(), "Brake check");
    }
}

TEST(A32xFlight, TheBeforeStartFlowFollowsTheBeaconAndTheFirstOfficerNeverSwitchesItOn) {
    Flight flight;
    readyOnTheRamp(flight);
    flight.set(var::Signs, 1);
    flight.readChecklist();  // cockpit preparation
    flight.settle();
    EXPECT_FALSE(flight.crew().state().isFlowStarted(a32x::flow::BeforeStart));
    EXPECT_NE(flight.nextAction(), "BEFORE START checklist");  // not before the flow
    flight.set(var::Beacon, 1);
    flight.settle();
    EXPECT_TRUE(flight.crew().state().isFlowDone(a32x::flow::BeforeStart));
    EXPECT_TRUE(flight.writes(var::Beacon).empty());
    EXPECT_EQ(flight.nextAction(), "BEFORE START checklist");
}

TEST(A32xFlight, TheFuelPumpsAreNotSwitchedOnByTheFirstOfficer) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    skipPreflight(flight);
    flight.settle();
    for (const auto pump : var::FuelPumps) {
        EXPECT_TRUE(flight.writes(pump).empty()) << pump;
    }
}

TEST(A32xFlight, TheFirstOfficerNeverWritesTheFuelPumpsBeforeTheShutdownInAWholeFlight) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Takeoff, {{"conf", "2"}, {"transitionAltitude", "6000"}});
    skipPreflight(flight);
    flight.set(var::Signs, 1);
    flight.readChecklist();  // cockpit preparation
    flight.set(var::Beacon, 1);
    flight.settle();
    flight.readChecklist();  // before start
    startEngines(flight);
    flight.settle();
    flight.readChecklist();  // after start
    flightControlCheck(flight);
    flight.press();  // clear on the left
    flight.settle();
    for (const auto pump : var::FuelPumps) {
        EXPECT_TRUE(flight.writes(pump).empty()) << pump;
        EXPECT_EQ(flight.value(pump), 0.0) << pump;
    }
    // the shutdown flow does switch them off (only), after the engines and the beacon
    for (const auto pump : var::FuelPumps) {
        flight.set(pump, 1);  // the captain's
    }
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.run(1000);
    flight.settle();
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.set(var::Engine1Combustion, 0);
    flight.set(var::Engine2Combustion, 0);
    flight.set(var::Engine1N2, 0);
    flight.set(var::Engine2N2, 0);
    flight.set(var::Beacon, 0);
    flight.run(1000);
    flight.settle();
    for (const auto pump : var::FuelPumps) {
        for (const double written : flight.writes(pump)) {
            EXPECT_EQ(written, 0.0) << pump;
        }
    }
}

TEST(A32xFlight, TheShutdownFlowWaitsForTheEnginesOffAndTheBeaconOff) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::Beacon, 1);
    for (const auto pump : var::FuelPumps) {
        flight.set(pump, 1);
    }
    flight.set(var::Engine1Combustion, 1);
    flight.set(var::Engine2Combustion, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.run(1000);
    flight.settle();
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::Parking);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumps[0]), 1.0);  // engines running
    flight.set(var::Engine1Combustion, 0);
    flight.set(var::Engine2Combustion, 0);
    flight.set(var::Engine1N2, 0);
    flight.set(var::Engine2N2, 0);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumps[0]), 1.0);  // beacon still on
    flight.set(var::Beacon, 0);
    flight.settle();
    EXPECT_EQ(flight.value(var::FuelPumps[0]), 0.0);
    EXPECT_TRUE(flight.writes(var::Beacon).empty());
}

TEST(A32xFlight, TheApuIsStartedTwentySecondsAfterTheMasterAndTheBleedFollowsTheParkingBrake) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterLanding);
    flight.settle();
    EXPECT_EQ(flight.writes(var::ApuMaster), std::vector<double>{1.0});
    ASSERT_EQ(flight.writes(var::ApuStart).size(), 2u);  // one click
    EXPECT_GT(flight.index("PM:apuStart") + 2, 0);  // no spoken phrase needed; just the click
    // without the APU available nothing is switched at the parking
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.run(1000);
    flight.settle();
    EXPECT_TRUE(flight.writes(var::ApuBleed).empty());
}

TEST(A32xFlight, TheApuBleedComesOnWithTheParkingBrakeWhenTheApuIsAvailable) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.set(var::ApuMaster, 1);
    flight.set(var::ApuAvail, 1);
    flight.run(1000);
    flight.settle();
    EXPECT_TRUE(flight.writes(var::ApuBleed).empty());  // not before the parking brake
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.run(1000);
    flight.settle();
    EXPECT_EQ(flight.value(var::ApuBleed), 1.0);
}

TEST(A32xFlight, TaxiLightsOffIsOfferedAfterTheAfterLandingChecklistAndSwitchesTheTwoLightsOff) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.set(var::NoseLight, 1);
    flight.set(var::RunwayTurnoff, 1);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterLanding);
    flight.settle();
    EXPECT_EQ(flight.nextAction(), "AFTER LANDING checklist");
    flight.readChecklist();
    EXPECT_EQ(flight.nextAction(), "Taxi lights off");
    flight.press();
    EXPECT_EQ(flight.spoken().back().substr(0, 3), "PF:");
    flight.settle();
    EXPECT_EQ(flight.value(var::NoseLight), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 0.0);
    EXPECT_NE(flight.nextAction(), "Taxi lights off");
}

TEST(A32xFlight, TheWingLightsAreNeverSwitchedOffOnTheGroundAtNightBeforeSecuringTheAircraft) {
    Flight flight;
    flight.set(var::TimeOfDay, 3);
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.set(var::WingLights, 1);
    flight.run(1000);
    flight.settle();
    flight.set(var::GroundSpeed, 0);
    flight.set(var::ParkingBrake, 1);
    flight.set(var::Engine1Combustion, 0);
    flight.set(var::Engine2Combustion, 0);
    flight.set(var::Engine1N2, 0);
    flight.set(var::Engine2N2, 0);
    flight.set(var::Beacon, 0);
    flight.run(1000);
    flight.settle();
    EXPECT_EQ(flight.value(var::WingLights), 1.0);
    EXPECT_TRUE(flight.writes(var::WingLights).empty());
}

TEST(A32xFlight, SsrPolicyVatsimTurnsTheTransponderOnAtTheBeaconAndToStandbyAtTheParking) {
    Flight flight;  // VATSIM by default
    readyOnTheRamp(flight);
    flight.set(var::Signs, 1);
    flight.readChecklist();
    flight.set(var::Beacon, 1);
    flight.settle();
    EXPECT_EQ(flight.value(var::XpdrOperation), 2.0);
    EXPECT_EQ(flight.value(var::XpdrAltReporting), 1.0);
    EXPECT_NE(flight.value(var::TcasMode), 2.0);  // the SSR policy only concerns the transponder
}

TEST(A32xFlight, SsrPolicyIvaoLeavesTheTransponderToTheLineUp) {
    Flight flight;
    flight.set(var::SsrPolicy, 1);
    readyOnTheRamp(flight);
    flight.set(var::Signs, 1);
    flight.readChecklist();
    flight.set(var::Beacon, 1);
    flight.settle();
    EXPECT_NE(flight.value(var::XpdrOperation), 2.0);
    EXPECT_NE(flight.value(var::XpdrAltReporting), 1.0);
    EXPECT_NE(flight.value(var::TcasMode), 2.0);
}

TEST(A32xFlight, TheTcasGoesToTaRaAtTheLineUpWithBothPolicies) {
    for (const bool ivao : {false, true}) {
        Flight flight;
        flight.set(var::SsrPolicy, ivao ? 1 : 0);
        takeoffReady(flight);
        EXPECT_NE(flight.value(var::TcasMode), 2.0);  // not before the line-up
        flight.readChecklist();
        lineUp(flight);
        EXPECT_EQ(flight.value(var::TcasMode), 2.0) << (ivao ? "IVAO" : "VATSIM");
        EXPECT_EQ(flight.value(var::XpdrOperation), 2.0);  // ON at the line-up at the latest
        EXPECT_EQ(flight.value(var::XpdrAltReporting), 1.0);
    }
}

TEST(A32xFlight, TheLineUpChimesWithOneClickOfCallsAllAndNoSeatBeltsCycle) {
    Flight flight;
    flight.set(var::CallsAll, 0);
    takeoffReady(flight);
    const double belts = flight.value(var::Signs);
    flight.readChecklist();
    lineUp(flight);
    EXPECT_EQ(flight.value(var::CallsAll), 2.0);  // one click: pressed (+1) and released (+1)
    EXPECT_EQ(flight.value(var::Signs), belts);
}

TEST(A32xFlight, AfterLandingWaitsForTheGroundSpoilersToBeDisarmed) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 0);  // still armed
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::Landing);
    flight.set(var::Speedbrake, 1);
    flight.run(1000);
    EXPECT_EQ(flight.phase(), FlightPhase::AfterLanding);
}

// --- clear on the left, lights, radar, transponder ---------------------------------------------------------------------


TEST(A32xFlight, ClearOnTheLeftIsOfferedStoppedAfterTheStartAndNotWhenMoving) {
    {
        Flight flight;
        afterStart(flight);
        flight.readChecklist();  // after start checklist
        flightControlCheck(flight);
        EXPECT_EQ(flight.nextAction(), "Clear on the left");
        EXPECT_EQ(flight.value(var::NoseLight), 0.0);
    }
    {
        Flight flight;
        takeoffReady(flight);  // moving at 10 kt: no offer
        EXPECT_NE(flight.nextAction(), "Clear on the left");
    }
}

TEST(A32xFlight, ClearOnTheLeftIsNotOfferedBeforeTheAfterStartChecklistAndTheFlightControlCheck) {
    Flight flight;
    afterStart(flight);
    // the after start flow is done: the checklist comes first, not the lights
    EXPECT_EQ(flight.nextAction(), "AFTER START checklist");
    EXPECT_FALSE(flight.said("PM:clearRight"));
    flight.readChecklist();
    EXPECT_EQ(flight.nextAction(), "Flight control check");
    EXPECT_FALSE(flight.said("PM:clearRight"));
    EXPECT_EQ(flight.value(var::NoseLight), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 0.0);
    // while the check runs
    flight.press();
    flight.set(var::ElevatorPosition, -1);
    flight.run(300);
    EXPECT_NE(flight.nextAction(), "Clear on the left");
    flight.set(var::ElevatorPosition, 0);
    flight.press(domain::CrewInput::Secondary);  // ended by the pilot flying
    EXPECT_EQ(flight.nextAction(), "Clear on the left");
    flight.settle();
    // nothing happened by himself: no answer, no lights, no write
    EXPECT_FALSE(flight.said("PM:clearRight"));
    EXPECT_TRUE(flight.writes(var::NoseLight).empty());
    EXPECT_TRUE(flight.writes(var::RunwayTurnoff).empty());
    flight.press();
    flight.settle();
    EXPECT_TRUE(flight.said("PM:clearRight"));
    EXPECT_EQ(flight.value(var::NoseLight), 1.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 1.0);
}

TEST(A32xFlight, TheTaxiLightsAreNotSwitchedOnWithoutTheCall) {
    Flight flight;
    afterStart(flight);
    flight.readChecklist();
    flightControlCheck(flight);
    flight.set(var::GroundSpeed, 10);
    flight.run(5000);
    EXPECT_FALSE(flight.said("PM:clearRight"));
    EXPECT_EQ(flight.value(var::NoseLight), 0.0);
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 0.0);
}

TEST(A32xFlight, AnAutobrakeAlreadyArmedAndATerrainLampAlreadyLitAreNotPressed) {
    Flight flight;
    flight.set(var::AutobrakeLamp[2], 1);
    flight.set(var::TerrainOnNdFoLamp, 1);
    afterStart(flight);
    EXPECT_TRUE(flight.writes(var::Autobrake[2]).empty());
    EXPECT_TRUE(flight.writes(var::TerrainOnNdFo).empty());
}

TEST(A32xFlight, AnOddAutobrakeCounterIsPressedOnce) {
    // the counter ended odd (a press without its release): one step is the press
    Flight flight;
    flight.set(var::Autobrake[2], 1);
    afterStart(flight);
    EXPECT_EQ(flight.writes(var::Autobrake[2]).size(), 1u);
}

TEST(A32xFlight, TheTcasGoesToStandbyAfterLandingAndTheTransponderOnlyWithIvao) {
    for (const bool ivao : {false, true}) {
        Flight flight;
        flight.set(var::SsrPolicy, ivao ? 1 : 0);
        flight.set(var::XpdrOperation, 2);
        flight.set(var::TcasMode, 2);
        ASSERT_TRUE(flight.crew().startFlight(0));
        flight.forcePhase(FlightPhase::Landing);
        flight.set(var::OnGround, 1);
        flight.set(var::GroundSpeed, 20);
        flight.set(var::Speedbrake, 1);
        flight.run(1000);
        flight.settle();
        EXPECT_EQ(flight.value(var::TcasMode), 0.0) << (ivao ? "IVAO" : "VATSIM");
        EXPECT_EQ(flight.value(var::XpdrOperation), ivao ? 0.0 : 2.0);
    }
}

namespace {

/** Runs the after landing flow of a landing just vacated */
void afterLanding(Flight& flight) {
    for (const auto& buttons : {std::span<const var::EfisButton>(var::FlightDirectors),
                                std::span<const var::EfisButton>(var::LocalizerScales),
                                std::span<const var::EfisButton>(var::EfisOptions)}) {
        for (const auto& entry : buttons) {
            flight.set(entry.button, 0);  // the press counters
        }
    }
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Landing);
    flight.set(var::OnGround, 1);
    flight.set(var::GroundSpeed, 20);
    flight.set(var::Speedbrake, 1);
    flight.run(1000);
    ASSERT_EQ(flight.phase(), FlightPhase::AfterLanding);
    flight.settle();
}

}  // namespace

TEST(A32xFlight, TheCockpitPreparationSwitchesOnTheFlightDirectorsThatAreOff) {
    for (const bool firstOn : {false, true}) {
        Flight flight;
        flight.set(var::FlightDirectors[0].lamp, firstOn ? 1 : 0);
        flight.set(var::FlightDirectors[1].lamp, 0);
        for (const auto& entry : var::FlightDirectors) {
            flight.set(entry.button, 0);  // the press counters
        }
        ASSERT_TRUE(flight.crew().startFlight(0));
        flight.run(60000);
        ASSERT_TRUE(flight.crew().state().isFlowDone(a32x::flow::CockpitPreparation));
        // one click each for those off, none for one already on
        EXPECT_EQ(flight.writes(var::FlightDirectors[0].button).size(), firstOn ? 0u : 2u);
        EXPECT_EQ(flight.writes(var::FlightDirectors[1].button).size(), 2u);
    }
}

TEST(A32xFlight, AfterLandingSwitchesOffTheFlightDirectorsTheLsTheEfisOptionsAndTheAdfVorThatAreOn) {
    Flight flight;
    // everything on the two EFIS control panels is on, as after an ILS approach with the needles displayed; the first
    // officer's EFIS 2 CSTR and the captain's NDB are off already
    for (const auto& entry : var::FlightDirectors) {
        flight.set(entry.lamp, 1);
    }
    for (const auto& entry : var::LocalizerScales) {
        flight.set(entry.lamp, 1);
    }
    for (const auto& entry : var::EfisOptions) {
        flight.set(entry.lamp, 1);
    }
    flight.set("L:I_FCU_EFIS2_CSTR", 0);
    flight.set("L:I_FCU_EFIS1_NDB", 0);
    for (const auto selector : var::EfisNavSelectors) {
        flight.set(selector, a32x::position::EfisNavOff);
    }
    flight.set(var::EfisNavSelectors[0], 0);  // EFIS 2 NAV1 on a needle
    flight.set(var::EfisNavSelectors[3], 2);  // EFIS 1 NAV2 on a needle
    flight.set(var::Ap1, 0);
    flight.set(var::Athr, 0);
    afterLanding(flight);

    for (const auto& entry : var::FlightDirectors) {
        EXPECT_EQ(flight.writes(entry.button).size(), 2u) << entry.button;  // one click each
    }
    for (const auto& entry : var::LocalizerScales) {
        EXPECT_EQ(flight.writes(entry.button).size(), 2u) << entry.button;
    }
    for (const auto& entry : var::EfisOptions) {
        const bool off = entry.lamp == "L:I_FCU_EFIS2_CSTR" || entry.lamp == "L:I_FCU_EFIS1_NDB";
        EXPECT_EQ(flight.writes(entry.button).size(), off ? 0u : 2u) << entry.button;
    }
    EXPECT_EQ(flight.writes(var::EfisNavSelectors[0]), std::vector<double>{a32x::position::EfisNavOff});
    EXPECT_EQ(flight.writes(var::EfisNavSelectors[3]), std::vector<double>{a32x::position::EfisNavOff});
    EXPECT_TRUE(flight.writes(var::EfisNavSelectors[1]).empty());
    EXPECT_TRUE(flight.writes(var::EfisNavSelectors[2]).empty());
    // the first officer's side first, then the captain's
    ASSERT_GE(flight.firstWrite(var::FlightDirector2), 0);
    EXPECT_LT(flight.firstWrite(var::FlightDirector2), flight.firstWrite(var::FlightDirector1));
    // the autopilot and the autothrottle are never touched; the APU still starts
    EXPECT_TRUE(flight.writes(var::Ap1).empty());
    EXPECT_TRUE(flight.writes(var::Ap2).empty());
    EXPECT_TRUE(flight.writes(var::Athr).empty());
    EXPECT_EQ(flight.writes(var::ApuStart).size(), 2u);
}

TEST(A32xFlight, AfterLandingPressesNothingOnTheEfisPanelsWhenEverythingIsOffAlready) {
    Flight flight;
    for (const auto& buttons : {std::span<const var::EfisButton>(var::FlightDirectors),
                                std::span<const var::EfisButton>(var::LocalizerScales),
                                std::span<const var::EfisButton>(var::EfisOptions)}) {
        for (const auto& entry : buttons) {
            flight.set(entry.lamp, 0);
        }
    }
    for (const auto selector : var::EfisNavSelectors) {
        flight.set(selector, a32x::position::EfisNavOff);
    }
    afterLanding(flight);
    for (const auto& buttons : {std::span<const var::EfisButton>(var::FlightDirectors),
                                std::span<const var::EfisButton>(var::LocalizerScales),
                                std::span<const var::EfisButton>(var::EfisOptions)}) {
        for (const auto& entry : buttons) {
            EXPECT_TRUE(flight.writes(entry.button).empty()) << entry.button;
        }
    }
    for (const auto selector : var::EfisNavSelectors) {
        EXPECT_TRUE(flight.writes(selector).empty()) << selector;
    }
}

TEST(A32xFlight, TheWingLightsComeOnDescendingThroughTenThousandFeetOnlyAtNight) {
    for (const bool night : {false, true}) {
        Flight flight;
        flight.set(var::TimeOfDay, night ? 3 : 1);
        ASSERT_TRUE(flight.crew().startFlight(0));
        flight.forcePhase(FlightPhase::Descent);
        flight.set(var::OnGround, 0);
        flight.set(var::GearPosition, 0);
        flight.set(var::IndicatedAltitude, 11000);
        flight.set(var::VerticalSpeed, -1500);
        flight.run(500);
        flight.set(var::IndicatedAltitude, 9500);
        flight.run(500);
        flight.settle();
        EXPECT_EQ(flight.value(var::WingLights), night ? 1.0 : 0.0);
    }
}

TEST(A32xFlight, AirConditioningAndOtherChecklistItemsAreNeverAsRequired) {
    domain::VariableSnapshot empty;
    for (const auto& list : a32x::normalChecklists()) {
        for (const auto& item : list.items) {
            if (!item.response) {
                continue;
            }
            for (const auto& id : item.response(empty)) {
                EXPECT_NE(id, "respAsRequired") << list.id << " / " << item.name;
            }
        }
    }
}

// --- transition -------------------------------------------------------------------------------------------------------

TEST(A32xFlight, TheTransitionAltitudeDefaultsTo18000WhenNothingIsBriefed) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Climb);
    flight.set(var::OnGround, 0);
    flight.set(var::VerticalSpeed, 1500);
    flight.set(var::IndicatedAltitude, 17000);
    flight.run(500);
    EXPECT_FALSE(flight.said("PM:transitionStandardSet"));
    flight.set(var::IndicatedAltitude, 18100);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:transitionStandardSet"));
}

TEST(A32xFlight, StandardIsNotPulledWhenTheBaroAlreadyShowsIt) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.set(var::Efis2Qnh, 0);
    flight.forcePhase(FlightPhase::Climb);
    flight.set(var::OnGround, 0);
    flight.set(var::VerticalSpeed, 1500);
    flight.set(var::IndicatedAltitude, 17000);
    flight.run(500);
    flight.set(var::IndicatedAltitude, 18100);
    flight.run(500);
    EXPECT_TRUE(flight.writes(var::Efis2BaroStd).empty());
}

TEST(A32xFlight, TheDescentTransitionReadsInchesWhenTheBaroIsInInches) {
    Flight flight;
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.brief(domain::BriefingKind::Approach, {{"transitionLevel", "70"}});
    flight.forcePhase(FlightPhase::Descent);
    flight.set(var::OnGround, 0);
    flight.set(var::Efis2Qnh, 0);
    flight.set(var::Efis1BaroMode, 0);
    flight.set(var::Efis1BaroInch, 29.92);
    flight.set(var::VerticalSpeed, -1500);
    flight.set(var::IndicatedAltitude, 8000);
    flight.set(var::PressureAltitude, 8000);
    flight.run(500);
    flight.set(var::IndicatedAltitude, 6900);
    flight.set(var::PressureAltitude, 6900);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:transitionAltimeter"));
    EXPECT_FALSE(flight.said("PM:transitionQnh"));
    EXPECT_EQ(flight.value(var::Efis2Qnh), 1.0);
}

// --- cabin ready on the FAP -------------------------------------------------------------------------------------------

TEST(A32xFlight, CabinReadyIsSetOnTheFapWhenTheCabinIsSecureAndResetAfterTheTakeoff) {
    auto panel = std::make_shared<FakeCabinPanel>();
    Flight flight(panel);
    takeoffReady(flight);
    flight.readChecklist();
    flight.run(4 * 60 * 1000);
    ASSERT_FALSE(panel->cabinReady.empty());
    EXPECT_TRUE(panel->cabinReady.front());
    flight.forcePhase(FlightPhase::AfterTakeoff);
    flight.set(var::OnGround, 0);
    flight.run(1000);
    EXPECT_FALSE(panel->cabinReady.back());
}

TEST(A32xFlight, TheModuleWorksWithoutAFapGateway) {
    Flight flight;  // no panel: nothing to call
    takeoffReady(flight);
    flight.run(4 * 60 * 1000);
    SUCCEED();
}

TEST(A32xFlight, EveryPhraseOfTheModuleIsInTheCatalogue) {
    // the catalogue check (voices/check_catalogue.py) scans the literals; here the order labels exist for every order
    for (const auto& id : {"announceTakeoff", "gearUp", "flapsOne", "flapsTwo", "flapsThree", "flapsFull", "flapsZero",
                           "gearDown", "goAroundFlaps"}) {
        EXPECT_NE(a32x::orderLabel(id), std::string(id)) << id;
    }
}

// --- approach: configuration orders at any time, go-around, minimums, speed check --------------------------------------------

namespace {

/** In the approach phase, in the air, in the given configuration (flaps lever position, gear down) */
void inTheApproach(Flight& flight, bool gearDown, int flaps, double ias, double radioAltitude = 2500) {
    ASSERT_TRUE(flight.crew().startFlight(0));
    flight.forcePhase(FlightPhase::Approach);
    flight.set(var::OnGround, 0);
    flight.set(var::GearPosition, gearDown ? 1 : 0);
    flight.set(var::Flaps, flaps);
    flight.set(var::IndicatedAirspeed, ias);
    flight.set(var::IndicatedAltitude, radioAltitude + 500);
    flight.set(var::RadioAltitude, radioAltitude);
    flight.set(var::VerticalSpeed, -700);
    flight.run(500);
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

TEST(A32xFlight, EveryFlapsOrderIsAnsweredSpeedCheckBeforeTheReadback) {
    Flight flight;
    inTheApproach(flight, false, 0, 220);
    ASSERT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    ASSERT_GE(flight.index("PF:flapsOne"), 0);
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(flight.index("PF:flapsOne")) + 1], "PM:speedCheck");
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(flight.index("PF:flapsOne")) + 2], "PM:flapsOne");
    EXPECT_EQ(flight.value(var::Flaps), 1.0);
    // the gear is not a flaps order: no speed check
    flight.set(var::IndicatedAirspeed, 190);
    flight.press();  // flaps 2
    EXPECT_EQ(flight.count("PM:speedCheck"), 2);
    flight.press();  // gear down
    EXPECT_TRUE(flight.said("PM:gearDown"));
    EXPECT_EQ(flight.count("PM:speedCheck"), 2);
}

TEST(A32xFlight, TheFlapsRetractionAndTheGoAroundFlapsAreAnsweredSpeedCheckToo) {
    Flight flight;
    inTheApproach(flight, true, 4, 140, 300);
    flight.press(domain::CrewInput::Secondary);
    ASSERT_EQ(flight.phase(), FlightPhase::GoAround);
    EXPECT_EQ(flight.count("PM:speedCheck"), 1);
    EXPECT_EQ(flight.spoken()[static_cast<std::size_t>(flight.index("PM:speedCheck")) + 1], "PM:flapsThree");
    flight.set(var::RadioAltitude, 1200);
    flight.set(var::VerticalSpeed, 2000);
    flight.set(var::GearPosition, 0);
    flight.run(500);
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    EXPECT_EQ(flight.count("PM:speedCheck"), 2);
    EXPECT_TRUE(flight.said("PM:flapsOne"));
}

TEST(A32xFlight, TheGearCanBeAskedForAtAnyTimeOfTheApproachAndTheFlowsOfTheGearRun) {
    Flight flight;
    inTheApproach(flight, false, 0, 215);
    ASSERT_EQ(flight.nextAction(), "Flaps 1");
    auto ids = freeOrderIds(flight);
    EXPECT_TRUE(contains(ids, "gearDown"));
    EXPECT_TRUE(contains(ids, "flapsOne"));
    EXPECT_FALSE(contains(ids, "flapsTwo"));
    flight.giveFreeOrder("gearDown");
    EXPECT_EQ(flight.value(var::GearLever), 1.0);
    EXPECT_TRUE(flight.said("PF:gearDown"));
    EXPECT_TRUE(flight.said("PM:gearDown"));
    EXPECT_EQ(flight.count("PM:speedCheck"), 0);
    // the flow of the gear down (the ground spoilers armed...) runs
    flight.set(var::IndicatedAirspeed, 195);
    flight.settle();
    EXPECT_EQ(flight.value(var::RunwayTurnoff), 1.0);
    EXPECT_FALSE(contains(freeOrderIds(flight), "gearDown"));
    // the sequence goes on with the flaps, and skips the gear when it comes to it
    EXPECT_EQ(flight.nextAction(), "Flaps 1");
    flight.press();
    flight.press();
    EXPECT_EQ(flight.value(var::Flaps), 2.0);
    flight.set(var::IndicatedAirspeed, 180);
    flight.run(300);
    EXPECT_EQ(flight.nextAction(), "Flaps 3");
}

TEST(A32xFlight, TheNextFlapsCanBeAskedForBeforeTheGearAndTheGearTooFastIsAnsweredCheckSpeed) {
    Flight flight;
    inTheApproach(flight, false, 2, 180);
    ASSERT_EQ(flight.nextAction(), "Gear down");
    const auto ids = freeOrderIds(flight);
    EXPECT_TRUE(contains(ids, "flapsThree"));
    EXPECT_FALSE(contains(ids, "flapsFull"));  // the flaps stay in sequence
    flight.giveFreeOrder("flapsThree");
    EXPECT_EQ(flight.value(var::Flaps), 3.0);
    EXPECT_TRUE(flight.said("PM:flapsThree"));
    EXPECT_EQ(flight.value(var::GearPosition), 0.0);  // the gear is still pending
    flight.set(var::IndicatedAirspeed, 260);
    flight.giveFreeOrder("gearDown");
    EXPECT_TRUE(flight.said("PM:checkSpeed"));
    EXPECT_EQ(flight.value(var::GearPosition), 0.0);
}

TEST(A32xFlight, TheSecondaryButtonCallsTheGoAroundWithTheGearDown) {
    Flight flight;
    inTheApproach(flight, true, 4, 140, 800);
    ASSERT_EQ(flight.nextAction(), "LANDING checklist");
    flight.press();  // the landing checklist, being read
    ASSERT_TRUE(flight.crew().checklistRunner().running());
    flight.press(domain::CrewInput::Secondary);
    EXPECT_EQ(flight.phase(), FlightPhase::GoAround);
    EXPECT_FALSE(flight.crew().checklistRunner().running());
    EXPECT_TRUE(flight.said("PF:goAroundFlaps"));
    EXPECT_TRUE(flight.said("PM:flapsThree"));
    EXPECT_EQ(flight.value(var::Flaps), 3.0);
    EXPECT_FALSE(flight.crew().doneChecklists().contains(a32x::checklist::Landing));
    flight.set(var::VerticalSpeed, 1500);
    flight.set(var::RadioAltitude, 80);
    flight.run(500);
    EXPECT_TRUE(flight.said("PM:positiveClimb"));
    EXPECT_EQ(flight.nextAction(), "Gear up");
}

TEST(A32xFlight, TheGoAroundCannotBeCalledBeforeTheGearIsDownNorAfterTheTouchdown) {
    Flight flight;
    inTheApproach(flight, false, 1, 190, 1500);
    EXPECT_FALSE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.press(domain::CrewInput::Secondary);
    EXPECT_EQ(flight.phase(), FlightPhase::Approach);
    flight.set(var::GearPosition, 1);
    EXPECT_TRUE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.set(var::RadioAltitude, 30);
    flight.run(300);
    ASSERT_EQ(flight.phase(), FlightPhase::Landing);
    EXPECT_TRUE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.set(var::OnGround, 1);
    flight.set(var::RadioAltitude, 0);
    EXPECT_FALSE(flight.crew().goAroundAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
}

TEST(A32xFlight, ContinueAtTheMinimumsIsAnsweredCheck) {
    Flight flight;
    inTheApproach(flight, true, 4, 140, 600);
    flight.brief(domain::BriefingKind::Approach, {{"minimums", "200"}});
    EXPECT_FALSE(flight.crew().minimumsContinueAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.set(var::RadioAltitude, 290);
    EXPECT_TRUE(flight.crew().minimumsContinueAvailable(0, flight.aircraft(), domain::Seat::FirstOfficer));
    flight.continueAtMinimums();
    EXPECT_TRUE(flight.said("PF:minimumsContinue"));
    EXPECT_TRUE(flight.said("PM:check"));
    EXPECT_EQ(flight.phase(), FlightPhase::Approach);
}
