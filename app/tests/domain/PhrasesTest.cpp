#include <gtest/gtest.h>

#include "domain/Phrases.h"

using namespace vc::domain;
using Phrases = std::vector<PhraseId>;

TEST(Phrases, HundredsAreOnePhrasePerHundred) {
    EXPECT_EQ(phrases::number(100), (Phrases{"numHundreds1"}));
    EXPECT_EQ(phrases::number(400), (Phrases{"numHundreds4"}));
    EXPECT_EQ(phrases::number(900), (Phrases{"numHundreds9"}));
}

TEST(Phrases, ThousandsAreReadDigitByDigitFollowedByTheHundreds) {
    EXPECT_EQ(phrases::number(5000), (Phrases{"numFive", "numThousand"}));
    EXPECT_EQ(phrases::number(2500), (Phrases{"numTwo", "numThousand", "numHundreds5"}));
    EXPECT_EQ(phrases::number(12400), (Phrases{"numOne", "numTwo", "numThousand", "numHundreds4"}));
}

TEST(Phrases, OtherNumbersAreReadDigitByDigit) {
    EXPECT_EQ(phrases::number(145), (Phrases{"numOne", "numFour", "numFive"}));
    EXPECT_EQ(phrases::number(15), (Phrases{"numOne", "numFive"}));
}

TEST(Phrases, AltitudeUsesTheHundredPhrases) {
    EXPECT_EQ(phrases::altitude("5500"), (Phrases{"numFive", "numThousand", "numHundreds5", "numFeet"}));
}
