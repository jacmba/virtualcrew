#include <gtest/gtest.h>

#include "application/voice/SpokenNumbersEs.h"

using namespace vc::app;

namespace {

std::optional<long> number(const std::string& text, std::size_t maxDigits = 6) {
    const auto parsed = parseSpokenNumberEs(spokenWordsEs(text), 0, maxDigits);
    return parsed ? std::optional<long>(parsed->value) : std::nullopt;
}

std::string altitude(const std::string& text) {
    const auto parsed = parseSpokenAltitudeEs(spokenWordsEs(text), 0);
    return parsed ? parsed->text : "";
}

}  // namespace

TEST(SpokenWordsEs, AreLowercaseWithoutPunctuationAndWithoutAccents) {
    EXPECT_EQ(spokenWordsEs("Pista dos-siete, IZQUIERDA."), (std::vector<std::string>{"pista", "dos", "siete", "izquierda"}));
    // UTF-8: "veintiséis", "ÁÉÍÓÚ ñ ü"
    EXPECT_EQ(spokenWordsEs("veintis\xC3\xA9is"), (std::vector<std::string>{"veintiseis"}));
    EXPECT_EQ(spokenWordsEs("\xC3\x81\xC3\x89\xC3\x8D\xC3\x93\xC3\x9A \xC3\xB1 \xC3\xBC"),
              (std::vector<std::string>{"aeiou", "n", "u"}));
    EXPECT_EQ(spokenWordsEs("altitud inicial 5000"), (std::vector<std::string>{"altitud", "inicial", "5000"}));
}

TEST(SpokenNumbersEs, DigitByDigit) {
    EXPECT_EQ(number("uno cuatro cinco"), 145);
    EXPECT_EQ(number("uno cero uno tres"), 1013);
    EXPECT_EQ(number("dos cero cero"), 200);
    EXPECT_EQ(number("cero nueve"), 9);
    EXPECT_EQ(parseSpokenNumberEs(spokenWordsEs("cero nueve"), 0)->digits, "09");
    EXPECT_EQ(number("27"), 27);
    EXPECT_EQ(number("un"), 1);
    EXPECT_EQ(number("seis siete ocho"), 678);
}

TEST(SpokenNumbersEs, SimpleWordsAndPairs) {
    EXPECT_EQ(number("diez"), 10);
    EXPECT_EQ(number("once"), 11);
    EXPECT_EQ(number("quince"), 15);
    EXPECT_EQ(number("dieciseis"), 16);
    EXPECT_EQ(number("diecis\xC3\xA9is"), 16);
    EXPECT_EQ(number("diecinueve"), 19);
    EXPECT_EQ(number("veinte"), 20);
    EXPECT_EQ(number("veintiuno"), 21);
    EXPECT_EQ(number("veintiseis"), 26);
    EXPECT_EQ(number("veintis\xC3\xA9is"), 26);
    EXPECT_EQ(number("veintinueve"), 29);
    EXPECT_EQ(number("treinta"), 30);
    EXPECT_EQ(number("treinta y cinco"), 35);
    EXPECT_EQ(number("veinte y cinco"), 25);
    EXPECT_EQ(number("noventa y nueve"), 99);
    EXPECT_EQ(number("uno cuarenta y cinco"), 145);
    EXPECT_EQ(number("diez trece"), 1013);
    EXPECT_EQ(number("tres cincuenta"), 350);
}

TEST(SpokenNumbersEs, WithScales) {
    EXPECT_EQ(number("cien"), 100);
    EXPECT_EQ(number("ciento cuarenta y cinco"), 145);
    EXPECT_EQ(number("ciento cuarenta y dos"), 142);
    EXPECT_EQ(number("ciento cinco"), 105);
    EXPECT_EQ(number("doscientos"), 200);
    EXPECT_EQ(number("doscientos diez"), 210);
    EXPECT_EQ(number("quinientos"), 500);
    EXPECT_EQ(number("setecientos"), 700);
    EXPECT_EQ(number("novecientos noventa y ocho"), 998);
    EXPECT_EQ(number("mil"), 1000);
    EXPECT_EQ(number("mil trece"), 1013);
    EXPECT_EQ(number("mil quinientos"), 1500);
    EXPECT_EQ(number("dos mil"), 2000);
    EXPECT_EQ(number("cinco mil quinientos"), 5500);
    EXPECT_EQ(number("treinta y cinco mil"), 35000);
    EXPECT_EQ(number("doce mil cuatrocientos"), 12400);
    EXPECT_EQ(number("noventa y nueve mil novecientos noventa y nueve"), 99999);
}

TEST(SpokenNumbersEs, AviationThousands) {
    EXPECT_EQ(number("uno dos mil"), 12000);
    EXPECT_EQ(number("uno cero mil"), 10000);
    EXPECT_EQ(number("uno cinco mil"), 15000);
    EXPECT_EQ(number("uno dos mil cuatrocientos"), 12400);
}

TEST(SpokenNumbersEs, ComposedAndDigitByDigitReadingsAgree) {
    // a scale word says the number is composed; without one the words are digits (or pairs)
    EXPECT_EQ(number("ciento cuarenta y dos"), 142);
    EXPECT_EQ(number("uno cuatro dos"), 142);
    EXPECT_EQ(number("uno cuarenta y dos"), 142);
    EXPECT_EQ(number("cinco mil"), 5000);
    EXPECT_EQ(number("cinco cero cero cero"), 5000);
    EXPECT_EQ(number("dos cinco"), 25);
}

TEST(SpokenNumbersEs, StopAtTheMaximumOfDigitsAndAtOtherWords) {
    EXPECT_EQ(number("dos siete cero", 2), 27);
    EXPECT_EQ(number("uno cuatro cinco izquierda", 3), 145);
    EXPECT_EQ(parseSpokenNumberEs(spokenWordsEs("uno cuatro cinco izquierda"), 0, 3)->words, 3u);
    EXPECT_FALSE(number("ciento cuarenta y dos", 2));  // a composed reading that is too long is not cut
    EXPECT_FALSE(number("izquierda"));
    EXPECT_FALSE(number(""));
    EXPECT_FALSE(number("y"));
}

TEST(SpokenNumbersEs, ScaleWordsAreRecognized) {
    EXPECT_TRUE(isSpokenScaleWordEs("ciento"));
    EXPECT_TRUE(isSpokenScaleWordEs("cien"));
    EXPECT_TRUE(isSpokenScaleWordEs("quinientos"));
    EXPECT_TRUE(isSpokenScaleWordEs("mil"));
    EXPECT_FALSE(isSpokenScaleWordEs("cinco"));
}

TEST(SpokenNumbersEs, Decimals) {
    const auto decimal = [](const std::string& text) { return parseSpokenDecimalEs(spokenWordsEs(text), 0); };
    EXPECT_NEAR(decimal("uno cero uno tres coma dos")->value, 1013.2, 1e-9);
    EXPECT_EQ(decimal("uno cero uno tres coma dos")->words, 6u);
    EXPECT_NEAR(decimal("treinta coma cinco")->value, 30.5, 1e-9);
    EXPECT_NEAR(decimal("cero coma cinco cinco")->value, 0.55, 1e-9);
    EXPECT_NEAR(decimal("cinco coma izquierda")->value, 5.0, 1e-9);
    EXPECT_EQ(decimal("cinco coma izquierda")->words, 1u);
    EXPECT_NEAR(decimal("ciento veinte")->value, 120.0, 1e-9);
    EXPECT_FALSE(decimal("coma cinco"));
}

TEST(SpokenAltitudesEs, ThousandsOfFeet) {
    EXPECT_EQ(altitude("cinco mil"), "5000");
    EXPECT_EQ(altitude("cinco mil pies"), "5000");
    EXPECT_EQ(parseSpokenAltitudeEs(spokenWordsEs("cinco mil pies"), 0)->words, 3u);
    EXPECT_EQ(altitude("cinco mil quinientos"), "5500");
    EXPECT_EQ(altitude("mil quinientos pies"), "1500");
    EXPECT_EQ(altitude("cinco cero cero cero"), "5000");
    EXPECT_EQ(altitude("uno cero mil"), "10000");
    EXPECT_EQ(altitude("tres"), "");  // not an altitude
}

TEST(SpokenAltitudesEs, FlightLevels) {
    EXPECT_EQ(altitude("nivel de vuelo siete cero"), "FL070");
    EXPECT_EQ(altitude("nivel de vuelo setenta"), "FL070");
    EXPECT_EQ(altitude("nivel siete cero"), "FL070");
    EXPECT_EQ(altitude("nivel de vuelo tres cinco cero"), "FL350");
    EXPECT_EQ(altitude("nivel de vuelo trescientos cincuenta"), "FL350");
    EXPECT_EQ(altitude("nivel de vuelo tres cincuenta"), "FL350");
    EXPECT_EQ(altitude("nivel de vuelo cien"), "FL100");
    EXPECT_EQ(altitude("fl tres cinco cero"), "FL350");
    EXPECT_EQ(altitude("efe ele tres cinco cero"), "FL350");
    EXPECT_EQ(altitude("nivel de vuelo"), "");
    EXPECT_EQ(altitude("nivel de crucero"), "");
}
