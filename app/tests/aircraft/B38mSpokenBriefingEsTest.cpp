#include <gtest/gtest.h>

#include "aircraft/b38m/briefing/B38mSpokenBriefingEs.h"

using namespace vc;
using domain::BriefingKind;
using domain::BriefingValues;

namespace {

BriefingValues takeoff(const std::string& transcript) {
    return b38m::parseSpokenBriefingEs(BriefingKind::Takeoff, transcript);
}

BriefingValues approach(const std::string& transcript) {
    return b38m::parseSpokenBriefingEs(BriefingKind::Approach, transcript);
}

}  // namespace

TEST(SpokenTakeoffBriefingEs, ARealisticBriefingGivesItsValuesAndIgnoresTheRest) {
    const auto values = takeoff(
        "buenos dias esta es la salida pista en uso dos siete izquierda flaps cinco empuje reducido con temperatura "
        "asumida las velocidades uve uno ciento cuarenta y cinco rotacion ciento cuarenta y nueve uve dos ciento "
        "cincuenta y dos ascenso inicial cinco mil pies qnh mil trece nivel de crucero nivel de vuelo trescientos "
        "cincuenta packs apagados secuencia de arranque dos y luego uno antihielo apagado elevacion del destino "
        "ciento veinte pies en caso de fallo de motor antes de uve uno rechazamos despues de uve uno continuamos "
        "en linea recta ascendemos a la altitud de aceleracion mil quinientos pies las amenazas son pajaros y niebla");
    EXPECT_EQ(values.at("runway"), "27L");
    EXPECT_EQ(values.at("flaps"), "5");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    EXPECT_EQ(values.at("initialAltitude"), "5000");
    EXPECT_EQ(values.at("qnh"), "1013");
    EXPECT_EQ(values.at("cruiseAltitude"), "FL350");
    EXPECT_EQ(values.at("packs"), "OFF");
    EXPECT_EQ(values.at("startSequence"), "2 then 1");
    EXPECT_EQ(values.at("antiIce"), "OFF");
    EXPECT_EQ(values.at("landingElevation"), "120");
    EXPECT_EQ(values.count("engineFailure"), 0u);
    EXPECT_EQ(values.count("threats"), 0u);
    EXPECT_EQ(values.size(), 12u);
}

TEST(SpokenTakeoffBriefingEs, TheSameBriefingWithAccentsAndDigitByDigitSpeeds) {
    const auto values = takeoff(
        "Pista en uso dos siete derecha, flaps uno cinco, uve uno uno cuatro cinco, rotaci\xC3\xB3n uno cuatro nueve, "
        "uve dos uno cinco dos. Ascenso inicial nivel de vuelo siete cero. Alt\xC3\xADmetro uno cero uno tres. "
        "Nivel de crucero tres cinco cero. Packs en auto. Anti hielo motores y alas.");
    EXPECT_EQ(values.at("runway"), "27R");
    EXPECT_EQ(values.at("flaps"), "15");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    EXPECT_EQ(values.at("initialAltitude"), "FL070");
    EXPECT_EQ(values.at("qnh"), "1013");
    EXPECT_EQ(values.at("cruiseAltitude"), "FL350");
    EXPECT_EQ(values.at("packs"), "ON");
    EXPECT_EQ(values.at("antiIce"), "ENG+WING");
}

TEST(SpokenTakeoffBriefingEs, TheRunwayInSeveralWays) {
    EXPECT_EQ(takeoff("pista dos siete izquierda").at("runway"), "27L");
    EXPECT_EQ(takeoff("pista veintisiete derecha").at("runway"), "27R");
    EXPECT_EQ(takeoff("pista veintis\xC3\xA9is").at("runway"), "26");
    EXPECT_EQ(takeoff("pista cero nueve").at("runway"), "09");
    EXPECT_EQ(takeoff("pista nueve").at("runway"), "09");
    EXPECT_EQ(takeoff("pista treinta y seis central").at("runway"), "36C");
    EXPECT_EQ(takeoff("pista de despegue cero nueve centro").at("runway"), "09C");
    EXPECT_EQ(takeoff("pista en uso es la uno ocho").at("runway"), "18");
    EXPECT_EQ(takeoff("pista dos siete cero").at("runway"), "27");
    EXPECT_EQ(takeoff("pista dos siete lef").at("runway"), "27L");
    EXPECT_EQ(takeoff("pista dos siete left").at("runway"), "27L");
    EXPECT_EQ(takeoff("pista dos siete rait").at("runway"), "27R");
    EXPECT_EQ(takeoff("pista uno ocho center").at("runway"), "18C");
    EXPECT_EQ(takeoff("pista rumbo dos siete cero").count("runway"), 0u);
    EXPECT_EQ(takeoff("pista cuatro cero").count("runway"), 0u);
    EXPECT_EQ(takeoff("pista cuarenta").count("runway"), 0u);
}

TEST(SpokenTakeoffBriefingEs, TheFlapsAreOneOfTheChoices) {
    EXPECT_EQ(takeoff("flaps uno").at("flaps"), "1");
    EXPECT_EQ(takeoff("flaps quince").at("flaps"), "15");
    EXPECT_EQ(takeoff("flaps uno cinco").at("flaps"), "15");
    EXPECT_EQ(takeoff("flaps diez").at("flaps"), "10");
    EXPECT_EQ(takeoff("flaps veinticinco").at("flaps"), "25");
    EXPECT_EQ(takeoff("flap cinco").at("flaps"), "5");
    EXPECT_EQ(takeoff("flaps de despegue cinco").at("flaps"), "5");
    EXPECT_EQ(takeoff("flaps cinco uve uno uno cuatro cinco").at("flaps"), "5");
    EXPECT_EQ(takeoff("flaps arriba segun programa").count("flaps"), 0u);
    EXPECT_EQ(takeoff("flaps treinta").count("flaps"), 0u);
}

TEST(SpokenTakeoffBriefingEs, TheSmallModelMishearsTheFlaps) {
    EXPECT_EQ(takeoff("flas cinco").at("flaps"), "5");
    EXPECT_EQ(takeoff("flats uno").at("flaps"), "1");
    EXPECT_EQ(takeoff("plas cinco").at("flaps"), "5");
}

TEST(SpokenTakeoffBriefingEs, TheSpeedsInTheSpanishWay) {
    auto values = takeoff("uve uno ciento cuarenta y cinco uve erre ciento cuarenta y nueve uve dos ciento cincuenta y dos");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    values = takeoff("uve uno uno cuatro cinco uve r uno cuatro nueve uve dos uno cinco dos");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    values = takeoff("uve uno es ciento cuarenta y dos rotacion a ciento cuarenta y cinco velocidad uve dos igual ciento cincuenta");
    EXPECT_EQ(values.at("v1"), "142");
    EXPECT_EQ(values.at("vr"), "145");
    EXPECT_EQ(values.at("v2"), "150");
    values = takeoff("uve uno uno cuarenta y dos uve erre uno cuarenta y seis uve dos uno cincuenta");
    EXPECT_EQ(values.at("v1"), "142");
    EXPECT_EQ(values.at("vr"), "146");
    EXPECT_EQ(values.at("v2"), "150");
}

TEST(SpokenTakeoffBriefingEs, TheSpeedsTheEnglishWayAsASpanishSpeakerSaysThem) {
    auto values = takeoff("vi uan uno cuatro cinco vi ar uno cuatro nueve vi tu uno cinco dos");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    values = takeoff("vi uan ciento cuarenta y dos vi ar ciento cuarenta y seis vi tu ciento cincuenta");
    EXPECT_EQ(values.at("v1"), "142");
    EXPECT_EQ(values.at("vr"), "146");
    EXPECT_EQ(values.at("v2"), "150");
    values = takeoff("vi uno uno cuatro cinco vi ar uno cuatro nueve vi dos uno cinco dos");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    values = takeoff("v1 145 vr 149 v2 152");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
}

TEST(SpokenTakeoffBriefingEs, TheSmallModelMishearsTheKeywordsOfTheSpeeds) {
    // b and v merge in Spanish: "be uno uno cuatro cinco"
    const auto values = takeoff("be uno uno cuatro cinco be erre uno cuatro nueve be dos uno cinco dos");
    EXPECT_EQ(values.at("v1"), "145");
    EXPECT_EQ(values.at("vr"), "149");
    EXPECT_EQ(values.at("v2"), "152");
    EXPECT_EQ(takeoff("br uno cuatro nueve").at("vr"), "149");
    // ordinary words only count with the speed digit by digit
    EXPECT_TRUE(takeoff("be uno ciento por ciento seguro ve dos personas vi tu coche").empty());
    EXPECT_TRUE(takeoff("ve uno doscientos").empty());
}

TEST(SpokenTakeoffBriefingEs, AKeywordWithoutAValueIsSkipped) {
    const auto values =
        takeoff("antes de uve uno rechazamos despues de uve uno continuamos rotacion y subimos uve dos mas quince");
    EXPECT_EQ(values.count("v1"), 0u);
    EXPECT_EQ(values.count("vr"), 0u);
    EXPECT_EQ(values.count("v2"), 0u);
    EXPECT_TRUE(takeoff("").empty());
    EXPECT_TRUE(takeoff("buenos dias a todos que tiempo tan bueno hace hoy").empty());
}

TEST(SpokenTakeoffBriefingEs, ALaterMentionOverridesTheEarlierOne) {
    const auto values =
        takeoff("uve uno ciento cuarenta y cinco pista dos siete izquierda perdon uve uno ciento cuarenta y seis pista dos seis");
    EXPECT_EQ(values.at("v1"), "146");
    EXPECT_EQ(values.at("runway"), "26");
    EXPECT_EQ(takeoff("packs on perdon packs off").at("packs"), "OFF");
}

TEST(SpokenTakeoffBriefingEs, ValuesOutOfRangeAreRejected) {
    EXPECT_EQ(takeoff("uve uno cinco").count("v1"), 0u);
    EXPECT_EQ(takeoff("uve uno quinientos").count("v1"), 0u);
    EXPECT_EQ(takeoff("rotacion cuatrocientos cincuenta").count("vr"), 0u);
    EXPECT_EQ(takeoff("qnh ochocientos ochenta y ocho").count("qnh"), 0u);
    EXPECT_EQ(takeoff("altimetro dos nueve nueve dos").count("qnh"), 0u);  // inches of mercury: not for the form
    EXPECT_EQ(takeoff("elevacion del campo veinte mil").count("landingElevation"), 0u);
    EXPECT_EQ(takeoff("elevacion del campo menos tres mil").count("landingElevation"), 0u);
    EXPECT_EQ(takeoff("ascenso inicial cincuenta").count("initialAltitude"), 0u);
    EXPECT_EQ(takeoff("pista cuarenta y cinco").count("runway"), 0u);
}

TEST(SpokenTakeoffBriefingEs, AltitudesInFeetOrFlightLevels) {
    EXPECT_EQ(takeoff("ascenso inicial cinco mil pies").at("initialAltitude"), "5000");
    EXPECT_EQ(takeoff("altitud inicial tres mil quinientos pies").at("initialAltitude"), "3500");
    EXPECT_EQ(takeoff("ascenso inicial nivel de vuelo siete cero").at("initialAltitude"), "FL070");
    EXPECT_EQ(takeoff("subimos a nivel siete cero").at("initialAltitude"), "FL070");
    EXPECT_EQ(takeoff("estamos autorizados a nivel de vuelo setenta").at("initialAltitude"), "FL070");
    EXPECT_EQ(takeoff("autorizados a cinco mil").at("initialAltitude"), "5000");
    EXPECT_EQ(takeoff("ascender a mil quinientos").at("initialAltitude"), "1500");
    EXPECT_EQ(takeoff("nivel de crucero tres cinco cero").at("cruiseAltitude"), "FL350");
    EXPECT_EQ(takeoff("nivel de crucero nivel de vuelo tres cinco cero").at("cruiseAltitude"), "FL350");
    EXPECT_EQ(takeoff("crucero nivel de vuelo trescientos cincuenta").at("cruiseAltitude"), "FL350");
    EXPECT_EQ(takeoff("altitud de crucero treinta y cinco mil pies").at("cruiseAltitude"), "FL350");
    EXPECT_EQ(takeoff("nivel de crucero tres seis cero").at("cruiseAltitude"), "FL360");
    EXPECT_EQ(takeoff("subimos a la altitud de aceleracion").count("initialAltitude"), 0u);
}

TEST(SpokenTakeoffBriefingEs, TheQnhInHectopascals) {
    EXPECT_EQ(takeoff("qnh uno cero uno tres").at("qnh"), "1013");
    EXPECT_EQ(takeoff("cu ene hache mil trece").at("qnh"), "1013");
    EXPECT_EQ(takeoff("q n h diez trece").at("qnh"), "1013");
    EXPECT_EQ(takeoff("altimetro mil trece").at("qnh"), "1013");
    EXPECT_EQ(takeoff("alt\xC3\xADmetro mil trece").at("qnh"), "1013");
    EXPECT_EQ(takeoff("presi\xC3\xB3n novecientos noventa y ocho").at("qnh"), "998");
    EXPECT_EQ(takeoff("qnh nueve nueve ocho").at("qnh"), "998");
    EXPECT_EQ(takeoff("qnh es de mil quince").at("qnh"), "1015");
}

TEST(SpokenTakeoffBriefingEs, Packs) {
    EXPECT_EQ(takeoff("packs off").at("packs"), "OFF");
    EXPECT_EQ(takeoff("packs on").at("packs"), "ON");
    EXPECT_EQ(takeoff("packs apagados").at("packs"), "OFF");
    EXPECT_EQ(takeoff("packs desconectados").at("packs"), "OFF");
    EXPECT_EQ(takeoff("packs encendidos").at("packs"), "ON");
    EXPECT_EQ(takeoff("packs conectados").at("packs"), "ON");
    EXPECT_EQ(takeoff("packs en auto").at("packs"), "ON");
    EXPECT_EQ(takeoff("paks auto").at("packs"), "ON");
    EXPECT_EQ(takeoff("pas apagados").at("packs"), "OFF");
    EXPECT_EQ(takeoff("packs de despegue apagados").at("packs"), "OFF");
    EXPECT_EQ(takeoff("packs y luego arrancamos").count("packs"), 0u);
}

TEST(SpokenTakeoffBriefingEs, StartSequence) {
    EXPECT_EQ(takeoff("secuencia de arranque uno y luego dos").at("startSequence"), "1 then 2");
    EXPECT_EQ(takeoff("secuencia de arranque dos y luego uno").at("startSequence"), "2 then 1");
    EXPECT_EQ(takeoff("arrancamos primero el dos y luego el uno").at("startSequence"), "2 then 1");
    EXPECT_EQ(takeoff("arrancamos primero el uno y despues el dos").at("startSequence"), "1 then 2");
    EXPECT_EQ(takeoff("secuencia de arranque motor uno seguido del dos").at("startSequence"), "1 then 2");
    EXPECT_EQ(takeoff("arranque dos y uno").at("startSequence"), "2 then 1");
    EXPECT_EQ(takeoff("despues del arranque antihielo").count("startSequence"), 0u);
    EXPECT_EQ(takeoff("arrancamos los motores").count("startSequence"), 0u);
    EXPECT_EQ(takeoff("arrancamos el uno y luego el uno").count("startSequence"), 0u);
}

TEST(SpokenTakeoffBriefingEs, TheOtherNamesOfTheBriefingAtTheStartDoNotGetInTheWay) {
    for (const char* opening : {"briefing de salida", "briefing de despegue"}) {
        const auto values = takeoff(std::string(opening) + " pista en uso dos siete izquierda flaps cinco packs apagados");
        EXPECT_EQ(values.at("runway"), "27L") << opening;
        EXPECT_EQ(values.at("flaps"), "5") << opening;
        EXPECT_EQ(values.at("packs"), "OFF") << opening;
    }
    for (const char* opening : {"briefing de aproximacion", "briefing de llegada"}) {
        const auto values = approach(std::string(opening) + " ils pista dos siete derecha minimos doscientos pies");
        EXPECT_EQ(values.at("approach"), "ILS") << opening;
        EXPECT_EQ(values.at("runway"), "27R") << opening;
    }
}

TEST(SpokenTakeoffBriefingEs, AntiIceAndLandingElevation) {
    EXPECT_EQ(takeoff("antihielo motores y alas").at("antiIce"), "ENG+WING");
    EXPECT_EQ(takeoff("anti hielo solo motor").at("antiIce"), "ENG");
    EXPECT_EQ(takeoff("antihielo apagado").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("anti hielo desconectado").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("antihielo no requerido").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("sin antihielo").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("antiais off").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("antiice off").at("antiIce"), "OFF");
    EXPECT_EQ(takeoff("anti hielo conectado").count("antiIce"), 0u);  // on, but where? the form needs engine or wings
    EXPECT_EQ(takeoff("elevacion del destino menos cincuenta").at("landingElevation"), "-50");
    EXPECT_EQ(takeoff("elevacion del campo uno dos cero").at("landingElevation"), "120");
    EXPECT_EQ(takeoff("elevaci\xC3\xB3n de destino ciento veinte pies").at("landingElevation"), "120");
    EXPECT_EQ(takeoff("elevacion del destino cero").at("landingElevation"), "0");
}

TEST(SpokenTakeoffBriefingEs, TheApproachKeywordsDoNothingInATakeoffBriefing) {
    EXPECT_TRUE(takeoff("autobrake maximo minimos doscientos aproximacion ils").empty());
}

TEST(SpokenApproachBriefingEs, ARealisticBriefing) {
    const auto values = approach(
        "vamos a hacer la aproximacion ils pista dos siete izquierda minimos doscientos diez pies flaps treinta "
        "autobrake dos uve ref ciento cuarenta y dos en caso de motor y al aire ascendemos en linea recta a tres mil "
        "pies en caso de fallo de motor mantenemos el rumbo este no es el ultimo vuelo las amenazas son pajaros y "
        "viento");
    EXPECT_EQ(values.at("approach"), "ILS");
    EXPECT_EQ(values.at("runway"), "27L");
    EXPECT_EQ(values.at("minimums"), "210");
    EXPECT_EQ(values.at("flaps"), "30");
    EXPECT_EQ(values.at("autobrake"), "2");
    EXPECT_EQ(values.at("vref"), "142");
    EXPECT_EQ(values.at("goAroundAltitude"), "3000");
    EXPECT_EQ(values.at("lastFlight"), "NO");
    EXPECT_EQ(values.count("threats"), 0u);
    EXPECT_EQ(values.size(), 8u);
}

TEST(SpokenApproachBriefingEs, ApproachTypes) {
    EXPECT_EQ(approach("aproximaci\xC3\xB3n rnav").at("approach"), "RNAV");
    EXPECT_EQ(approach("aproximacion erre nav").at("approach"), "RNAV");
    EXPECT_EQ(approach("aproximacion ere nav").at("approach"), "RNAV");
    EXPECT_EQ(approach("aproximacion rnp").at("approach"), "RNAV");
    EXPECT_EQ(approach("aproximacion erre ene pe").at("approach"), "RNAV");
    EXPECT_EQ(approach("aproximacion vor").at("approach"), "VOR");
    EXPECT_EQ(approach("aproximacion bor").at("approach"), "VOR");
    EXPECT_EQ(approach("aproximacion con localizador").at("approach"), "LOC");
    EXPECT_EQ(approach("aproximacion ndb").at("approach"), "NDB");
    EXPECT_EQ(approach("aproximacion ene de be").at("approach"), "NDB");
    EXPECT_EQ(approach("aproximacion visual").at("approach"), "VISUAL");
    EXPECT_EQ(approach("aproximacion ils").at("approach"), "ILS");
    EXPECT_EQ(approach("aproximacion i ele ese").at("approach"), "ILS");
    EXPECT_EQ(approach("ils z pista dos siete").at("approach"), "ILS");
    EXPECT_EQ(approach("tenemos la pista visual desde lejos").count("approach"), 0u);
    EXPECT_EQ(approach("el localizador esta caido").count("approach"), 0u);
    EXPECT_EQ(approach("primero ils y luego aproximacion visual").at("approach"), "VISUAL");
}

TEST(SpokenApproachBriefingEs, MinimumsFlapsAutobrakeAndSpeeds) {
    EXPECT_EQ(approach("minimos doscientos").at("minimums"), "200");
    EXPECT_EQ(approach("m\xC3\xADnimos de ciento cincuenta pies").at("minimums"), "150");
    EXPECT_EQ(approach("altitud de decision dos cero cero").at("minimums"), "200");
    EXPECT_EQ(approach("altura de decisi\xC3\xB3n ciento noventa pies").at("minimums"), "190");
    EXPECT_EQ(approach("da doscientos diez").at("minimums"), "210");
    EXPECT_EQ(approach("minimos cinco").count("minimums"), 0u);
    EXPECT_EQ(approach("flaps cuarenta").at("flaps"), "40");
    EXPECT_EQ(approach("flaps tres cero").at("flaps"), "30");
    EXPECT_EQ(approach("flaps de aterrizaje treinta").at("flaps"), "30");
    EXPECT_EQ(approach("flaps quince para la frustrada").count("flaps"), 0u);
    EXPECT_EQ(approach("autobrake max").at("autobrake"), "MAX");
    EXPECT_EQ(approach("autobrake maximo").at("autobrake"), "MAX");
    EXPECT_EQ(approach("auto brake tres").at("autobrake"), "3");
    EXPECT_EQ(approach("autofreno uno").at("autobrake"), "1");
    EXPECT_EQ(approach("auto freno dos").at("autobrake"), "2");
    EXPECT_EQ(approach("autobrake en dos").at("autobrake"), "2");
    EXPECT_EQ(approach("otobreik dos").at("autobrake"), "2");
    EXPECT_EQ(approach("auto breik max").at("autobrake"), "MAX");
    EXPECT_EQ(approach("\xC3\xB3tobreik tres").at("autobrake"), "3");
    EXPECT_EQ(approach("autobrake cuatro").count("autobrake"), 0u);
    EXPECT_EQ(approach("uve ref uno tres ocho").at("vref"), "138");
    EXPECT_EQ(approach("vref ciento treinta y ocho").at("vref"), "138");
    EXPECT_EQ(approach("vref uno treinta y ocho").at("vref"), "138");
    EXPECT_EQ(approach("velocidad de referencia ciento treinta y ocho").at("vref"), "138");
    EXPECT_EQ(approach("velocidad de aproximacion uno tres ocho").at("vref"), "138");
    EXPECT_EQ(approach("vi ref uno tres ocho").at("vref"), "138");
    EXPECT_EQ(approach("uve ref cinco").count("vref"), 0u);
}

TEST(SpokenApproachBriefingEs, TheGoAroundAltitudeAndTheLastFlight) {
    EXPECT_EQ(approach("motor y al aire altitud tres mil pies").at("goAroundAltitude"), "3000");
    EXPECT_EQ(approach("altitud de motor y al aire tres mil").at("goAroundAltitude"), "3000");
    EXPECT_EQ(approach("altitud de frustrada tres mil").at("goAroundAltitude"), "3000");
    EXPECT_EQ(approach("aproximaci\xC3\xB3n frustrada subimos a cuatro mil pies").at("goAroundAltitude"), "4000");
    EXPECT_EQ(approach("aproximacion frustrada nivel de vuelo uno cero cero").at("goAroundAltitude"), "FL100");
    EXPECT_EQ(approach("frustrada en linea recta ascendemos a tres mil pies").at("goAroundAltitude"), "3000");
    EXPECT_EQ(approach("motor y al aire mantenemos dos mil quinientos").at("goAroundAltitude"), "2500");
    EXPECT_EQ(approach("motor y al aire flaps quince").count("goAroundAltitude"), 0u);
    EXPECT_EQ(approach("ultimo vuelo del dia si").at("lastFlight"), "YES");
    EXPECT_EQ(approach("es el \xC3\xBAltimo vuelo").at("lastFlight"), "YES");
    EXPECT_EQ(approach("ultimo tramo").at("lastFlight"), "YES");
    EXPECT_EQ(approach("ultimo vuelo no").at("lastFlight"), "NO");
    EXPECT_EQ(approach("este no es el ultimo vuelo").at("lastFlight"), "NO");
}

TEST(SpokenApproachBriefingEs, ALaterMentionOverridesTheEarlierOne) {
    const auto values = approach("autobrake dos perdon autobrake tres minimos doscientos minimos ciento noventa");
    EXPECT_EQ(values.at("autobrake"), "3");
    EXPECT_EQ(values.at("minimums"), "190");
}

TEST(SpokenApproachBriefingEs, TheTakeoffKeywordsDoNothingInAnApproachBriefing) {
    EXPECT_TRUE(approach("packs apagados qnh mil trece secuencia de arranque uno y luego dos antihielo apagado").empty());
}
