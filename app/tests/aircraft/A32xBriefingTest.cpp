// The briefings of the Fenix A320 family: fields and defaults, the values the SOP reads, the English and Spanish
// dictation parsers and the briefing speech.

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "aircraft/a32x/A32xModule.h"
#include "aircraft/a32x/A32xControls.h"
#include "aircraft/a32x/A32xSop.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/a32x/briefing/A32xBriefing.h"
#include "aircraft/a32x/briefing/A32xSpokenBriefing.h"
#include "aircraft/a32x/briefing/A32xSpokenBriefingEs.h"
#include "domain/Crew.h"
#include "domain/SessionVariables.h"
#include "domain/VariableReader.h"

using namespace vc;
using domain::BriefingKind;
using domain::BriefingValues;
namespace var = a32x::var;

namespace {

/** A crew state with nothing done */
class StubCrew final : public domain::CrewState {
public:
    [[nodiscard]] domain::FlightPhase phase() const override { return domain::FlightPhase::Preflight; }
    [[nodiscard]] bool isPreflightComplete() const override { return false; }
    [[nodiscard]] bool isChecklistDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isChecklistRunning() const override { return false; }
    [[nodiscard]] bool isFlowDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isFlowStarted(const std::string&) const override { return false; }
    [[nodiscard]] bool isCheckDone(const std::string&) const override { return false; }
    [[nodiscard]] bool isCheckRunning() const override { return false; }
    [[nodiscard]] bool isBriefingDone(domain::BriefingKind) const override { return false; }
    [[nodiscard]] const domain::ProcedureRunner* procedure(const std::string&) const override { return nullptr; }
    [[nodiscard]] bool busy() const override { return false; }
};

const app::BriefingField* field(const std::vector<app::BriefingField>& fields, const std::string& key) {
    const auto it = std::find_if(fields.begin(), fields.end(), [&](const auto& f) { return f.key == key; });
    return it == fields.end() ? nullptr : &*it;
}

BriefingValues takeoff(const std::string& transcript) {
    return a32x::parseSpokenBriefing(BriefingKind::Takeoff, transcript);
}
BriefingValues approach(const std::string& transcript) {
    return a32x::parseSpokenBriefing(BriefingKind::Approach, transcript);
}
BriefingValues takeoffEs(const std::string& transcript) {
    return a32x::parseSpokenBriefingEs(BriefingKind::Takeoff, transcript);
}
BriefingValues approachEs(const std::string& transcript) {
    return a32x::parseSpokenBriefingEs(BriefingKind::Approach, transcript);
}

std::vector<std::string> said(const domain::Utterances& speech) {
    std::vector<std::string> list;
    for (const auto& utterance : speech) {
        list.push_back(utterance.phrase);
    }
    return list;
}

bool contains(const std::vector<std::string>& list, const std::string& id) {
    return std::find(list.begin(), list.end(), id) != list.end();
}

}  // namespace

// --- fields ---------------------------------------------------------------------------------------------------------

TEST(A32xBriefingFields, TakeoffSpeedsDefaultToTheMcduValues) {
    domain::VariableSnapshot aircraft;
    aircraft.set(var::PerfV1, 138);
    aircraft.set(var::PerfVr, 141);
    aircraft.set(var::PerfV2, 0);  // not entered
    const auto fields = a32x::briefingFields(BriefingKind::Takeoff, aircraft);
    EXPECT_EQ(field(fields, "v1")->defaultValue, "138");
    EXPECT_EQ(field(fields, "vr")->defaultValue, "141");
    EXPECT_EQ(field(fields, "v2")->defaultValue, "");
    // not read at all: empty
    const auto empty = a32x::briefingFields(BriefingKind::Takeoff, domain::VariableSnapshot{});
    EXPECT_EQ(field(empty, "v1")->defaultValue, "");
}

TEST(A32xBriefingFields, ConfFlexAndPacksOfTheDeparture) {
    const auto fields = a32x::briefingFields(BriefingKind::Takeoff, domain::VariableSnapshot{});
    const auto* conf = field(fields, "conf");
    ASSERT_NE(conf, nullptr);
    EXPECT_EQ(conf->type, app::BriefingField::Type::Choice);
    EXPECT_EQ(conf->choices, (std::vector<std::string>{"1+F", "2", "3"}));
    EXPECT_EQ(conf->defaultValue, "1+F");
    ASSERT_NE(field(fields, "flex"), nullptr);
    const auto* packs = field(fields, "packs");
    ASSERT_NE(packs, nullptr);
    EXPECT_EQ(packs->choices, (std::vector<std::string>{"ON", "OFF"}));
    for (const char* key : {"runway", "sid", "initialAltitude", "transitionAltitude", "engineFailure", "threats"}) {
        EXPECT_NE(field(fields, key), nullptr) << key;
    }
}

TEST(A32xBriefingFields, TheArrivalHasTheLandingConfAutobrakeAndVapp) {
    const auto fields = a32x::briefingFields(BriefingKind::Approach, domain::VariableSnapshot{});
    EXPECT_EQ(field(fields, "conf")->choices, (std::vector<std::string>{"3", "FULL"}));
    EXPECT_EQ(field(fields, "conf")->defaultValue, "FULL");
    EXPECT_EQ(field(fields, "autobrake")->choices, (std::vector<std::string>{"LO", "MED", "MAX"}));
    EXPECT_EQ(field(fields, "lastFlight")->defaultValue, "NO");
    for (const char* key : {"approach", "runway", "minimums", "vapp", "goAroundAltitude", "threats"}) {
        EXPECT_NE(field(fields, key), nullptr) << key;
    }
}

TEST(A32xBriefingFields, TheModuleOffersThemAndUnderstandsSpokenBriefings) {
    a32x::A32xModule module;
    EXPECT_TRUE(module.understandsSpokenBriefing());
    EXPECT_FALSE(module.briefingFields(BriefingKind::Takeoff, domain::VariableSnapshot{}).empty());
    EXPECT_EQ(module.parseSpokenBriefing(BriefingKind::Takeoff, "runway two seven left", "en").at("runway"), "27L");
    EXPECT_EQ(module.parseSpokenBriefing(BriefingKind::Takeoff, "pista dos siete izquierda", "es").at("runway"), "27L");
}

TEST(A32xBriefingFields, TheAntiIceAfterStartIsAChoiceThatDefaultsToOff) {
    const auto fields = a32x::briefingFields(BriefingKind::Takeoff, domain::VariableSnapshot{});
    const auto* antiIce = field(fields, "antiIce");
    ASSERT_NE(antiIce, nullptr);
    EXPECT_EQ(antiIce->type, app::BriefingField::Type::Choice);
    EXPECT_EQ(antiIce->choices, (std::vector<std::string>{"OFF", "ENG", "ENG+WING"}));
    EXPECT_EQ(antiIce->defaultValue, "OFF");
    EXPECT_EQ(field(a32x::briefingFields(BriefingKind::Approach, domain::VariableSnapshot{}), "antiIce"), nullptr);
}

// --- the values the SOP reads ---------------------------------------------------------------------------------------

TEST(A32xBriefingVariables, TheAntiIceBecomesTheSettingTheSopReads) {
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"antiIce", "OFF"}}).at("antiIce"), "0");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"antiIce", "ENG"}}).at("antiIce"), "1");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"antiIce", "ENG+WING"}}).at("antiIce"), "2");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"antiIce", "eng + wing"}}).at("antiIce"), "2");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"antiIce", "2"}}).count("antiIce"), 1u);
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"conf", "2"}}).count("antiIce"), 0u);  // not briefed
}

TEST(A32xBriefingVariables, TheFormValuesBecomeTheNumbersTheSopReads) {
    auto values = a32x::briefingVariables(BriefingKind::Takeoff, {{"conf", "1+F"}, {"packs", "OFF"}, {"v1", "138"}});
    EXPECT_EQ(values.at("conf"), "1");
    EXPECT_EQ(values.at("packsOff"), "1");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"conf", "2"}, {"packs", "ON"}}).at("packsOff"), "0");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"conf", "3"}}).at("conf"), "3");
    // numbers already are what the SOP reads
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Takeoff, {{"conf", "2"}}).at("conf"), "2");

    values = a32x::briefingVariables(BriefingKind::Approach,
                                     {{"conf", "FULL"}, {"autobrake", "MED"}, {"lastFlight", "YES"}});
    EXPECT_EQ(values.at("conf"), "4");
    EXPECT_EQ(values.at("autobrake"), "2");
    EXPECT_EQ(values.at("lastFlight"), "1");
    values = a32x::briefingVariables(BriefingKind::Approach, {{"conf", "3"}, {"autobrake", "LO"}, {"lastFlight", "NO"}});
    EXPECT_EQ(values.at("conf"), "3");
    EXPECT_EQ(values.at("autobrake"), "1");
    EXPECT_EQ(values.at("lastFlight"), "0");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Approach, {{"autobrake", "MAX"}}).at("autobrake"), "3");
    EXPECT_EQ(a32x::briefingVariables(BriefingKind::Approach, {{"autobrake", "2"}, {"lastFlight", "1"}})
                  .at("lastFlight"),
              "1");
}

TEST(A32xBriefingVariables, TheSopReadsTheBriefedValuesThroughTheState) {
    a32x::A32xSop sop;
    domain::VariableSnapshot aircraft;
    aircraft.set(var::PerfV1, 140);
    aircraft.set(var::PerfVr, 145);
    const auto publish = [&](BriefingKind kind, const BriefingValues& values) {
        for (const auto& [key, value] : sop.briefingVariables(kind, values)) {
            try {
                aircraft.set(domain::briefingVariable(kind, key), std::stod(value));
            } catch (const std::exception&) {
            }
        }
    };
    publish(BriefingKind::Takeoff, {{"runway", "27L"}, {"conf", "1+F"}, {"v1", "128"}, {"packs", "OFF"}});
    EXPECT_EQ(a32x::state::v1(aircraft), 128.0);
    EXPECT_EQ(a32x::state::vr(aircraft), 145.0);  // not briefed: the MCDU
    EXPECT_EQ(a32x::state::briefedTakeoffConf(aircraft), 1);
    EXPECT_TRUE(a32x::state::briefedPacksOff(aircraft));
    publish(BriefingKind::Approach, {{"conf", "3"}, {"autobrake", "LO"}, {"lastFlight", "YES"}});
    EXPECT_EQ(a32x::state::briefedLandingConf(aircraft), 3);
    EXPECT_EQ(a32x::state::briefedAutobrake(aircraft), 1);
    EXPECT_TRUE(a32x::state::lastFlight(aircraft));
}

// --- English dictation ----------------------------------------------------------------------------------------------

TEST(A32xSpokenBriefing, ARealisticDepartureBriefing) {
    const auto values = takeoff(
        "departure briefing runway two seven left conf one plus f flex five eight v one one four five rotate one "
        "four nine v two one five two initial climb five thousand transition altitude six thousand packs off "
        "engine failure after v one we continue the threats are birds");
    EXPECT_EQ(values.at("runway"), "27L");
    EXPECT_EQ(values.at("conf"), "1+F");
    EXPECT_EQ(values.at("flex"), "58");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    EXPECT_EQ(values.at("initialAltitude"), "5000");
    EXPECT_EQ(values.at("transitionAltitude"), "6000");
    EXPECT_EQ(values.at("packs"), "OFF");
    EXPECT_EQ(values.count("engineFailure"), 0u);
    EXPECT_EQ(values.count("threats"), 0u);
}

TEST(A32xSpokenBriefing, TheAntiIceAfterStart) {
    EXPECT_EQ(takeoff("anti ice off").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("anti ice engines").at("antiIce"), "ENG");
    EXPECT_EQ(takeoff("anti ice engines and wings").at("antiIce"), "ENG+WING");
    EXPECT_EQ(takeoff("anti ice both").at("antiIce"), "ENG+WING");
    EXPECT_EQ(takeoff("no anti ice").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("anti ice on").count("antiIce"), 0u);  // on, but where? the form needs engines or wings
    EXPECT_EQ(takeoff("packs off").count("antiIce"), 0u);
    EXPECT_EQ(approach("anti ice off").count("antiIce"), 0u);
    const auto values = takeoff("runway two seven left packs on anti ice engines initial climb five thousand");
    EXPECT_EQ(values.at("antiIce"), "ENG");
    EXPECT_EQ(values.at("packs"), "ON");
    EXPECT_EQ(values.at("initialAltitude"), "5000");
}

TEST(A32xSpokenBriefing, TheConfInSeveralWays) {
    EXPECT_EQ(takeoff("conf one plus f").at("conf"), "1+F");
    EXPECT_EQ(takeoff("conf one").at("conf"), "1+F");
    EXPECT_EQ(takeoff("flaps one and f").at("conf"), "1+F");
    EXPECT_EQ(takeoff("conf 1 plus f").at("conf"), "1+F");
    EXPECT_EQ(takeoff("configuration two").at("conf"), "2");
    EXPECT_EQ(takeoff("conf three").at("conf"), "3");
    EXPECT_EQ(takeoff("conf full").count("conf"), 0u);  // not a takeoff configuration
    EXPECT_EQ(takeoff("conf two no wait conf three").at("conf"), "3");
}

TEST(A32xSpokenBriefing, FlexTemperatureOrToga) {
    EXPECT_EQ(takeoff("flex five eight").at("flex"), "58");
    EXPECT_EQ(takeoff("flex fifty eight").at("flex"), "58");
    EXPECT_EQ(takeoff("flex temperature fifty eight degrees").at("flex"), "58");
    EXPECT_EQ(takeoff("flex four zero").at("flex"), "40");
    EXPECT_EQ(takeoff("takeoff toga").at("flex"), "TOGA");
    EXPECT_EQ(takeoff("flex five eight not toga").at("flex"), "58");
    EXPECT_EQ(takeoff("no toga flex fifty").at("flex"), "50");
    EXPECT_EQ(takeoff("no toga today").count("flex"), 0u);
    EXPECT_EQ(takeoff("flex two hundred").count("flex"), 0u);
}

TEST(A32xSpokenBriefing, SpeedsTheEnglishWay) {
    EXPECT_EQ(takeoff("v one one three eight").at("v1"), "138");
    EXPECT_EQ(takeoff("vee one one three eight").at("v1"), "138");
    EXPECT_EQ(takeoff("v r one four one").at("vr"), "141");
    EXPECT_EQ(takeoff("rotate one four one").at("vr"), "141");
    EXPECT_EQ(takeoff("v two one four six").at("v2"), "146");
    EXPECT_EQ(takeoff("be one one three eight").at("v1"), "138");
    EXPECT_EQ(takeoff("before v one we reject").count("v1"), 0u);
}

TEST(A32xSpokenBriefing, PacksOnAndOff) {
    EXPECT_EQ(takeoff("packs off for takeoff").at("packs"), "OFF");
    EXPECT_EQ(takeoff("packs on").at("packs"), "ON");
    EXPECT_EQ(takeoff("packs normal").count("packs"), 0u);
}

TEST(A32xSpokenBriefing, ARealisticArrivalBriefing) {
    const auto values = approach(
        "arrival briefing ils approach runway two seven right minimums two hundred conf full autobrake medium "
        "vapp one three five go around altitude three thousand this is not the last flight threats are traffic");
    EXPECT_EQ(values.at("approach"), "ILS");
    EXPECT_EQ(values.at("runway"), "27R");
    EXPECT_EQ(values.at("minimums"), "200");
    EXPECT_EQ(values.at("conf"), "FULL");
    EXPECT_EQ(values.at("autobrake"), "MED");
    EXPECT_EQ(values.at("vapp"), "135");
    EXPECT_EQ(values.at("goAroundAltitude"), "3000");
    EXPECT_EQ(values.at("lastFlight"), "NO");
}

TEST(A32xSpokenBriefing, LandingConfAutobrakeAndApproachTypes) {
    EXPECT_EQ(approach("conf three").at("conf"), "3");
    EXPECT_EQ(approach("landing flaps full").at("conf"), "FULL");
    EXPECT_EQ(approach("conf two").count("conf"), 0u);
    EXPECT_EQ(approach("autobrake low").at("autobrake"), "LO");
    EXPECT_EQ(approach("auto brake max").at("autobrake"), "MAX");
    EXPECT_EQ(approach("autobrake high").count("autobrake"), 0u);
    EXPECT_EQ(approach("rnav approach").at("approach"), "RNAV");
    EXPECT_EQ(approach("visual approach").at("approach"), "VISUAL");
    EXPECT_EQ(approach("visual conditions").count("approach"), 0u);
    EXPECT_EQ(approach("v app one three zero").at("vapp"), "130");
    EXPECT_EQ(approach("last flight of the day yes").at("lastFlight"), "YES");
}

// --- Spanish dictation ----------------------------------------------------------------------------------------------

TEST(A32xSpokenBriefingEs, ARealisticDepartureBriefing) {
    const auto values = takeoffEs(
        "buenos dias esta es la salida pista en uso dos siete izquierda conf uno mas efe flex cincuenta y ocho "
        "las velocidades uve uno ciento cuarenta y cinco rotacion ciento cuarenta y nueve uve dos ciento "
        "cincuenta y dos ascenso inicial cinco mil pies altitud de transicion seis mil pies packs apagados "
        "en caso de fallo de motor antes de uve uno rechazamos las amenazas son pajaros");
    EXPECT_EQ(values.at("runway"), "27L");
    EXPECT_EQ(values.at("conf"), "1+F");
    EXPECT_EQ(values.at("flex"), "58");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    EXPECT_EQ(values.at("initialAltitude"), "5000");
    EXPECT_EQ(values.at("transitionAltitude"), "6000");
    EXPECT_EQ(values.at("packs"), "OFF");
}

TEST(A32xSpokenBriefingEs, ConfAndFlexInSeveralWays) {
    EXPECT_EQ(takeoffEs("flaps uno mas efe").at("conf"), "1+F");
    EXPECT_EQ(takeoffEs("conf uno").at("conf"), "1+F");
    EXPECT_EQ(takeoffEs("conf uan plas ef").at("conf"), "1+F");
    EXPECT_EQ(takeoffEs("configuracion dos").at("conf"), "2");
    EXPECT_EQ(takeoffEs("conf tres").at("conf"), "3");
    EXPECT_EQ(takeoffEs("flex cinco ocho").at("flex"), "58");
    EXPECT_EQ(takeoffEs("temperatura flex cincuenta grados").at("flex"), "50");
    EXPECT_EQ(takeoffEs("empuje toga").at("flex"), "TOGA");
    EXPECT_EQ(takeoffEs("sin toga flex cincuenta y cinco").at("flex"), "55");
}

TEST(A32xSpokenBriefingEs, SpeedsTheSpanishAndTheEnglishWay) {
    EXPECT_EQ(takeoffEs("uve uno ciento treinta y ocho").at("v1"), "138");
    EXPECT_EQ(takeoffEs("vi uan uno tres ocho").at("v1"), "138");
    EXPECT_EQ(takeoffEs("be uno uno tres ocho").at("v1"), "138");
    EXPECT_EQ(takeoffEs("uve erre uno cuatro uno").at("vr"), "141");
    EXPECT_EQ(takeoffEs("rotacion ciento cuarenta y uno").at("vr"), "141");
    EXPECT_EQ(takeoffEs("uve dos uno cuatro seis").at("v2"), "146");
    EXPECT_EQ(takeoffEs("vi tu ciento cuarenta y seis").at("v2"), "146");
}

TEST(A32xSpokenBriefingEs, TheAntiIceAfterStart) {
    EXPECT_EQ(takeoffEs("antihielo motores y alas").at("antiIce"), "ENG+WING");
    EXPECT_EQ(takeoffEs("anti hielo solo motor").at("antiIce"), "ENG");
    EXPECT_EQ(takeoffEs("antihielo apagado").at("antiIce"), "OFF");
    EXPECT_EQ(takeoffEs("anti hielo desconectado").at("antiIce"), "OFF");
    EXPECT_EQ(takeoffEs("antihielo no requerido").at("antiIce"), "OFF");
    EXPECT_EQ(takeoffEs("sin antihielo").at("antiIce"), "OFF");
    EXPECT_EQ(takeoffEs("antiais off").at("antiIce"), "OFF");
    EXPECT_EQ(takeoffEs("antiice off").at("antiIce"), "OFF");
    EXPECT_EQ(takeoffEs("anti hielo conectado").count("antiIce"), 0u);  // on, but where? the form needs engines or wings
    EXPECT_EQ(approachEs("antihielo apagado").count("antiIce"), 0u);
    const auto values = takeoffEs("pista dos siete izquierda packs apagados antihielo motores ascenso inicial cinco mil pies");
    EXPECT_EQ(values.at("antiIce"), "ENG");
    EXPECT_EQ(values.at("packs"), "OFF");
    EXPECT_EQ(values.at("runway"), "27L");
}

TEST(A32xSpokenBriefingEs, TheOtherNamesOfTheBriefingAtTheStartDoNotGetInTheWay) {
    for (const char* opening : {"briefing de salida", "briefing de despegue"}) {
        const auto values = takeoffEs(std::string(opening) + " pista dos siete izquierda conf dos packs apagados");
        EXPECT_EQ(values.at("runway"), "27L") << opening;
        EXPECT_EQ(values.at("conf"), "2") << opening;
        EXPECT_EQ(values.at("packs"), "OFF") << opening;
    }
    for (const char* opening : {"briefing de aproximacion", "briefing de llegada"}) {
        const auto values = approachEs(std::string(opening) + " ils pista dos siete derecha minimos doscientos pies");
        EXPECT_EQ(values.at("approach"), "ILS") << opening;
        EXPECT_EQ(values.at("runway"), "27R") << opening;
        EXPECT_EQ(values.at("minimums"), "200") << opening;
    }
}

TEST(A32xSpokenBriefingEs, PacksAndTheTransitionAltitude) {
    EXPECT_EQ(takeoffEs("packs apagados").at("packs"), "OFF");
    EXPECT_EQ(takeoffEs("packs encendidos").at("packs"), "ON");
    EXPECT_EQ(takeoffEs("altitud de transicion cinco mil").at("transitionAltitude"), "5000");
    EXPECT_EQ(takeoffEs("altitud de transicion nivel de vuelo siete cero").count("transitionAltitude"), 0u);
}

TEST(A32xSpokenBriefingEs, ARealisticArrivalBriefing) {
    const auto values = approachEs(
        "briefing de llegada aproximacion ils pista dos siete derecha minimos doscientos pies conf full "
        "autobrake medio vapp uno tres cinco motor y al aire tres mil pies este no es el ultimo vuelo");
    EXPECT_EQ(values.at("approach"), "ILS");
    EXPECT_EQ(values.at("runway"), "27R");
    EXPECT_EQ(values.at("minimums"), "200");
    EXPECT_EQ(values.at("conf"), "FULL");
    EXPECT_EQ(values.at("autobrake"), "MED");
    EXPECT_EQ(values.at("vapp"), "135");
    EXPECT_EQ(values.at("goAroundAltitude"), "3000");
    EXPECT_EQ(values.at("lastFlight"), "NO");
}

TEST(A32xSpokenBriefingEs, LandingConfAutobrakeAndVapp) {
    EXPECT_EQ(approachEs("conf tres").at("conf"), "3");
    EXPECT_EQ(approachEs("conf completo").at("conf"), "FULL");
    EXPECT_EQ(approachEs("flaps full").at("conf"), "FULL");
    EXPECT_EQ(approachEs("conf dos").count("conf"), 0u);
    EXPECT_EQ(approachEs("autofreno bajo").at("autobrake"), "LO");
    EXPECT_EQ(approachEs("otobreik low").at("autobrake"), "LO");
    EXPECT_EQ(approachEs("autobrake maximo").at("autobrake"), "MAX");
    EXPECT_EQ(approachEs("uve app uno tres cero").at("vapp"), "130");
    EXPECT_EQ(approachEs("ultimo vuelo del dia si").at("lastFlight"), "YES");
}

// --- the speech -----------------------------------------------------------------------------------------------------

TEST(A32xBriefingSpeech, TheDepartureBriefingReadsItsItems) {
    const auto speech = a32x::briefingSpeech(BriefingKind::Takeoff,
                                             {{"runway", "27L"}, {"conf", "1+F"}, {"flex", "58"}, {"v1", "138"},
                                              {"vr", "141"}, {"v2", "146"}, {"packs", "OFF"}, {"threats", "birds"}});
    const auto ids = said(speech);
    ASSERT_GE(ids.size(), 4u);
    EXPECT_EQ(ids.front(), "brReadyDeparture");
    EXPECT_EQ(ids[1], "goAhead");
    for (const char* id : {"brRunway", "brConf", "confOnePlusF", "brFlex", "brVOne", "brVR", "brVTwo", "brPacks",
                           "respOff", "brThreats", "brAsDiscussed"}) {
        EXPECT_TRUE(contains(ids, id)) << id;
    }
    EXPECT_FALSE(contains(ids, "brToga"));
    EXPECT_EQ(ids[ids.size() - 2], "brAnyQuestions");
    EXPECT_EQ(ids.back(), "noQuestions");
}

TEST(A32xBriefingSpeech, TogaAndMissingValuesAreHandled) {
    auto ids = said(a32x::briefingSpeech(BriefingKind::Takeoff, {{"flex", "TOGA"}, {"conf", "3"}}));
    EXPECT_TRUE(contains(ids, "brToga"));
    EXPECT_TRUE(contains(ids, "confThree"));
    EXPECT_FALSE(contains(ids, "brFlex"));
    EXPECT_FALSE(contains(ids, "brVOne"));  // no speed: the item is not read
    EXPECT_FALSE(contains(ids, "brRunway"));
    EXPECT_EQ(ids.back(), "noQuestions");
}

TEST(A32xBriefingSpeech, TheArrivalBriefingReadsItsItems) {
    const auto ids = said(a32x::briefingSpeech(
        BriefingKind::Approach, {{"approach", "ILS"}, {"runway", "27R"}, {"minimums", "200"}, {"conf", "FULL"},
                                 {"autobrake", "MED"}, {"vapp", "135"}, {"goAroundAltitude", "3000"}}));
    EXPECT_EQ(ids.front(), "brReadyApproach");
    for (const char* id : {"brApproach", "apIls", "brRunway", "brMinimums", "numFeet", "brConf", "confFull",
                           "brAutobrake", "respMedium", "brVapp", "brGoAroundAltitude"}) {
        EXPECT_TRUE(contains(ids, id)) << id;
    }
    EXPECT_EQ(ids.back(), "noQuestions");
}

TEST(A32xBriefingSpeech, TheSopClosesTheBriefing) {
    a32x::A32xSop sop;
    domain::VariableSnapshot aircraft;
    StubCrew crew;
    const domain::SopContext context{0, aircraft, crew};
    const auto speech = sop.briefingSpeech(BriefingKind::Takeoff, {{"conf", "2"}}, context);
    ASSERT_FALSE(speech.empty());
    EXPECT_EQ(speech.back().phrase, "brDepartureCompleted");
    EXPECT_EQ(sop.briefingSpeech(BriefingKind::Approach, {{"conf", "3"}}, context).back().phrase,
              "brApproachCompleted");
}
