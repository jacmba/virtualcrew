#include <gtest/gtest.h>

#include "application/voice/SpeechText.h"

using vc::app::spokenVariants;
using Variants = std::vector<std::string>;

namespace {

bool has(const Variants& variants, const std::string& text) {
    return std::find(variants.begin(), variants.end(), text) != variants.end();
}

}  // namespace

TEST(SpokenVariants, ThePhraseItselfComesFirstNormalized) {
    EXPECT_EQ(spokenVariants("Gear down.").front(), "gear down");
    EXPECT_EQ(spokenVariants("Gear down."), (Variants{"gear down"}));
    EXPECT_TRUE(spokenVariants("").empty());
    EXPECT_TRUE(spokenVariants("...").empty());
}

TEST(SpokenVariants, TwoDigitsAreSaidAsOneNumber) {
    EXPECT_EQ(spokenVariants("Flaps three zero"), (Variants{"flaps three zero", "flaps thirty"}));
    EXPECT_TRUE(has(spokenVariants("flaps one five green light"), "flaps fifteen green light"));
    EXPECT_TRUE(has(spokenVariants("two seven"), "twenty seven"));
    EXPECT_TRUE(has(spokenVariants("four zero"), "forty"));
    EXPECT_TRUE(has(spokenVariants("one zero"), "ten"));
}

TEST(SpokenVariants, ThreeDigitsHaveTheThreeNaturalForms) {
    const auto variants = spokenVariants("one four five");
    EXPECT_EQ(variants, (Variants{"one four five", "one forty five", "one hundred forty five",
                                  "one hundred and forty five"}));
    EXPECT_TRUE(has(spokenVariants("two zero zero"), "two hundred"));
    EXPECT_TRUE(has(spokenVariants("one zero five"), "one oh five"));
    EXPECT_TRUE(has(spokenVariants("one zero five"), "one hundred and five"));
}

TEST(SpokenVariants, FourDigitsAreSaidInPairs) {
    EXPECT_TRUE(has(spokenVariants("altimeter one zero one three"), "altimeter ten thirteen"));
    EXPECT_TRUE(has(spokenVariants("two nine nine two"), "twenty nine ninety two"));
    EXPECT_TRUE(has(spokenVariants("one zero zero five"), "ten oh five"));
    EXPECT_TRUE(has(spokenVariants("one zero zero zero"), "one thousand"));
    EXPECT_TRUE(has(spokenVariants("one nine zero zero"), "nineteen hundred"));
}

TEST(SpokenVariants, DigitsBeforeThousandAreOneNumber) {
    // the quantities are read digit by digit up to the thousands: "one two thousand four hundred"
    const auto variants = spokenVariants("One two thousand four hundred kilograms, pumps on.");
    EXPECT_EQ(variants, (Variants{"one two thousand four hundred kilograms pumps on",
                                  "twelve thousand four hundred kilograms pumps on"}));
}

TEST(SpokenVariants, NinerIsAlsoAcceptedAsNine) {
    EXPECT_EQ(spokenVariants("runway niner"), (Variants{"runway niner", "runway nine"}));
    EXPECT_TRUE(has(spokenVariants("two niner"), "twenty nine"));
}

TEST(SpokenVariants, NumbersWithLeadingZeroAndDecimalsAreLeftAlone) {
    EXPECT_EQ(spokenVariants("zero five"), (Variants{"zero five"}));
    EXPECT_EQ(spokenVariants("one two one decimal five"), (Variants{"one two one decimal five"}));
    EXPECT_EQ(spokenVariants("one"), (Variants{"one"}));
    EXPECT_EQ(spokenVariants("one two three four five"), (Variants{"one two three four five"}));
}

TEST(SpokenVariants, SeveralNumbersCombineAndTheCountStaysBounded) {
    const auto variants = spokenVariants("heading two seven zero altimeter one zero one three");
    EXPECT_EQ(variants.front(), "heading two seven zero altimeter one zero one three");
    EXPECT_LE(variants.size(), vc::app::MAX_SPOKEN_VARIANTS);
    EXPECT_TRUE(has(variants, "heading two seventy altimeter one zero one three"));
    EXPECT_TRUE(has(variants, "heading two seven zero altimeter ten thirteen"));  // one change before two changes

    EXPECT_EQ(spokenVariants("one four five", 2).size(), 2U);
    EXPECT_LE(spokenVariants("one four five one four five one four five one four five one four five").size(),
              vc::app::MAX_SPOKEN_VARIANTS);
}
