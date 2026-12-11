// The Fenix A320 family module: detection, controls (position switches and press counters), flows and checklists.

#include <gtest/gtest.h>

#include <set>
#include <string>

#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xLoadSheet.h"
#include "aircraft/a32x/A32xModule.h"
#include "aircraft/a32x/A32xSop.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/a32x/checklists/A32xChecklists.h"
#include "aircraft/a32x/flows/A32xFlows.h"
#include "application/AircraftRegistry.h"
#include "aircraft/b38m/B38mModule.h"
#include "domain/VariableReader.h"

using namespace vc;
using domain::CockpitAction;

namespace {

app::AircraftIdentity identity(std::string title, std::string model = "", std::string type = "") {
    return app::AircraftIdentity{std::move(model), std::move(type), std::move(title)};
}

}  // namespace

TEST(A32xModuleTest, MatchesTheLiveIdentityOfTheFenixA320) {
    a32x::A32xModule module;
    // as seen in the simulator
    EXPECT_TRUE(module.matches(identity("FenixA320 CFM SL", "ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text")));
}

TEST(A32xModuleTest, MatchesTheFenixVariants) {
    a32x::A32xModule module;
    EXPECT_TRUE(module.matches(identity("FenixA319 CFM SL")));
    EXPECT_TRUE(module.matches(identity("FenixA320 IAE SL")));
    EXPECT_TRUE(module.matches(identity("FenixA321 IAE SL")));
    EXPECT_TRUE(module.matches(identity("fenixa321 cfm")));
}

TEST(A32xModuleTest, DoesNotMatchOtherAircraft) {
    a32x::A32xModule module;
    // another A320 with the same ATC strings
    EXPECT_FALSE(module.matches(identity("Airbus A320neo", "ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text")));
    EXPECT_FALSE(module.matches(identity("Boeing 737 MAX 8", "B38M", "BOEING")));
    EXPECT_FALSE(module.matches(identity("Fenix")));
    EXPECT_FALSE(module.matches(identity("", "ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text")));
}

TEST(A32xModuleTest, TheRegistryFindsTheModuleOfEachAircraft) {
    app::AircraftRegistry registry;
    registry.add(std::make_unique<b38m::B38mModule>());
    registry.add(std::make_unique<a32x::A32xModule>());
    const auto fenix = registry.find(identity("FenixA320 CFM SL", "ATCCOM.AC_MODEL A320.0.text", "ATCCOM.ATC_NAME AIRBUS.0.text"));
    ASSERT_NE(fenix, nullptr);
    EXPECT_EQ(fenix->id(), "a32x");
    const auto boeing = registry.find(identity("Boeing 737 MAX 8", "B38M", "BOEING"));
    ASSERT_NE(boeing, nullptr);
    EXPECT_EQ(boeing->id(), "b38m");
}

TEST(A32xModuleTest, SubscribesToTheVariablesOfTheCountersItPresses) {
    a32x::A32xModule module;
    std::set<std::string> names;
    for (const auto& spec : module.variables()) {
        names.insert(spec.name);
    }
    for (const auto counter : {a32x::var::EcamTo, a32x::var::Autobrake[0], a32x::var::Autobrake[1],
                               a32x::var::Autobrake[2], a32x::var::AircraftType}) {
        EXPECT_TRUE(names.contains(std::string(counter))) << counter;
    }
}

TEST(A32xModuleTest, FenixIsReadyOnceItsAircraftTypeIsConfigured) {
    domain::VariableSnapshot aircraft;
    EXPECT_FALSE(a32x::state::fenixReady(aircraft));  // unwritten L-vars read 0
    aircraft.set(a32x::var::AircraftType, 0);
    EXPECT_FALSE(a32x::state::fenixReady(aircraft));
    aircraft.set(a32x::var::AircraftType, 3);
    EXPECT_TRUE(a32x::state::fenixReady(aircraft));
    aircraft.set(a32x::var::AircraftType, 5);
    EXPECT_FALSE(a32x::state::fenixReady(aircraft));
}

TEST(A32xControlsTest, PositionSwitchesAreWrittenWithTheirValue) {
    const auto actions = domain::flatten(a32x::controls::noseLight(a32x::position::NoseTakeoff));
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].kind, CockpitAction::Kind::SetVariable);
    EXPECT_EQ(actions[0].name, "L:S_OH_EXT_LT_NOSE");
    EXPECT_EQ(actions[0].value, 2.0);

    const auto flaps = domain::flatten(a32x::controls::flaps(a32x::flaps::Three));
    ASSERT_EQ(flaps.size(), 1u);
    EXPECT_EQ(flaps[0].name, "L:S_FC_FLAPS");
    EXPECT_EQ(flaps[0].value, 3.0);

    const auto landing = domain::flatten(a32x::controls::landingLights(false));
    ASSERT_EQ(landing.size(), 2u);
    EXPECT_EQ(landing[0].value, 1.0);  // OFF, not RETRACT
}

TEST(A32xControlsTest, PushButtonsAreStepsOfTheirCounter) {
    // the MIP buttons are clicked: press and release, +2 on the counter of the real Fenix
    for (const auto& gestures : {a32x::controls::takeoffConfigTest(), a32x::controls::autobrake(2)}) {
        const auto actions = domain::flatten(gestures);
        ASSERT_EQ(actions.size(), 2u);
        for (const auto& action : actions) {
            EXPECT_EQ(action.kind, CockpitAction::Kind::StepVariable);
            EXPECT_EQ(action.value, 1.0);
        }
    }
    EXPECT_EQ(domain::flatten(a32x::controls::autobrake(2))[0].name, "L:S_MIP_AUTOBRAKE_MAX");
    // the overhead and FCU buttons are single presses
    const auto ext = domain::flatten(a32x::controls::extPwrPress());
    ASSERT_EQ(ext.size(), 1u);
}

TEST(A32xControlsTest, TransitionBaroAndRadarControls) {
    const auto std = domain::flatten(a32x::controls::baroStandard(true));
    ASSERT_EQ(std.size(), 1u);
    EXPECT_EQ(std[0].name, "L:S_FCU_EFIS2_BARO_STD");
    EXPECT_EQ(std[0].value, 1.0);
    const auto qnh = domain::flatten(a32x::controls::baroQnh(false));
    ASSERT_EQ(qnh.size(), 1u);
    EXPECT_EQ(qnh[0].name, "L:S_FCU_EFIS1_BARO_STD");
    EXPECT_EQ(qnh[0].value, -1.0);
    EXPECT_EQ(domain::flatten(a32x::controls::weatherRadarSys(a32x::position::RadarSys1))[0].name, "L:S_WR_SYS");
    EXPECT_EQ(domain::flatten(a32x::controls::xpdrOperation(a32x::position::XpdrOn))[0].value, 2.0);
}

TEST(A32xModuleTest, SubscribesToTheNewCockpitVariables) {
    a32x::A32xModule module;
    std::set<std::string> names;
    for (const auto& spec : module.variables()) {
        names.insert(spec.name);
    }
    for (const auto name : {a32x::var::WeatherRadarSys, a32x::var::XpdrOperation, a32x::var::XpdrAltReporting,
                            a32x::var::TerrainOnNdFoLamp, a32x::var::Efis2BaroStd, a32x::var::Efis2Qnh,
                            a32x::var::Efis2BaroHpa, a32x::var::TimeOfDay}) {
        EXPECT_TRUE(names.contains(std::string(name))) << name;
    }
}

TEST(A32xSopTest, FlowsAndChecklistsAreWellFormed) {
    a32x::A32xSop sop;
    std::set<std::string> ids;
    for (const auto& definition : sop.flows()) {
        EXPECT_TRUE(ids.insert(definition.flow.id).second) << definition.flow.id;
        EXPECT_FALSE(definition.flow.items.empty()) << definition.flow.id;
    }
    EXPECT_TRUE(ids.contains(a32x::flow::LineUp));
    for (const auto& event : sop.preflightSchedule()) {
        EXPECT_TRUE(ids.contains(event.flowId)) << event.flowId;
    }
    for (const auto& list : sop.checklists()) {
        EXPECT_FALSE(list.items.empty()) << list.id;
    }
}

TEST(A32xLoadSheetTest, TheProfileFollowsTheVariant) {
    EXPECT_EQ(a32x::loadSheetProfile(a32x::variantOf(2)).aircraftType, "A319");
    EXPECT_EQ(a32x::loadSheetProfile(a32x::variantOf(3)).maxTakeoffWeight, 78000.0);
    EXPECT_EQ(a32x::loadSheetProfile(a32x::variantOf(4)).maxZeroFuelWeight, 73800.0);
    EXPECT_EQ(a32x::variantOf(0), a32x::Variant::A320);
}
