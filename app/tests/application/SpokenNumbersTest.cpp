#include <gtest/gtest.h>

#include "application/voice/SpokenBriefing.h"
#include "application/voice/SpokenNumbers.h"

using namespace vc::app;

namespace {

std::optional<long> number(const std::string& text, std::size_t maxDigits = 6) {
    const auto parsed = parseSpokenNumber(spokenWords(text), 0, maxDigits);
    return parsed ? std::optional<long>(parsed->value) : std::nullopt;
}

std::string altitude(const std::string& text) {
    const auto parsed = parseSpokenAltitude(spokenWords(text), 0);
    return parsed ? parsed->text : "";
}

}  // namespace

TEST(SpokenWords, AreLowercaseWithoutPunctuationAndNinerIsNine) {
    EXPECT_EQ(spokenWords("Runway two-seven, left. Niner oh"),
              (std::vector<std::string>{"runway", "two", "seven", "left", "nine", "zero"}));
}

TEST(SpokenNumbers, DigitByDigit) {
    EXPECT_EQ(number("one four five"), 145);
    EXPECT_EQ(number("one zero one three"), 1013);
    EXPECT_EQ(number("two zero zero"), 200);
    EXPECT_EQ(number("zero niner"), 9);
    EXPECT_EQ(parseSpokenNumber(spokenWords("zero niner"), 0)->digits, "09");
    EXPECT_EQ(number("27"), 27);
}

TEST(SpokenNumbers, InPairs) {
    EXPECT_EQ(number("one forty five"), 145);
    EXPECT_EQ(number("twenty seven"), 27);
    EXPECT_EQ(number("ten thirteen"), 1013);
    EXPECT_EQ(number("three fifty"), 350);
    EXPECT_EQ(number("fifteen"), 15);
}

TEST(SpokenNumbers, WithScales) {
    EXPECT_EQ(number("a hundred and forty five"), 145);
    EXPECT_EQ(number("one hundred forty five"), 145);
    EXPECT_EQ(number("two hundred"), 200);
    EXPECT_EQ(number("five thousand"), 5000);
    EXPECT_EQ(number("five thousand five hundred"), 5500);
    EXPECT_EQ(number("fifteen hundred"), 1500);
    EXPECT_EQ(number("twelve thousand four hundred"), 12400);
    EXPECT_EQ(number("one thousand and thirteen"), 1013);
    EXPECT_EQ(number("one zero thousand"), 10000);
}

TEST(SpokenNumbers, StopAtTheMaximumOfDigitsAndAtOtherWords) {
    EXPECT_EQ(number("two seven zero", 2), 27);
    EXPECT_EQ(number("one four five left", 3), 145);
    EXPECT_EQ(parseSpokenNumber(spokenWords("one four five left"), 0, 3)->words, 3u);
    EXPECT_FALSE(number("left"));
    EXPECT_FALSE(number(""));
}

TEST(SpokenAltitudes, ThousandsOfFeet) {
    EXPECT_EQ(altitude("five thousand"), "5000");
    EXPECT_EQ(altitude("five thousand feet"), "5000");
    EXPECT_EQ(altitude("five thousand five hundred"), "5500");
    EXPECT_EQ(altitude("fifteen hundred"), "1500");
    EXPECT_EQ(altitude("five zero zero zero"), "5000");
    EXPECT_EQ(altitude("one zero thousand"), "10000");
    EXPECT_EQ(altitude("three"), "");  // not an altitude
}

TEST(SpokenAltitudes, FlightLevels) {
    EXPECT_EQ(altitude("flight level seven zero"), "FL070");
    EXPECT_EQ(altitude("flight level seventy"), "FL070");
    EXPECT_EQ(altitude("flight level three five zero"), "FL350");
    EXPECT_EQ(altitude("flight level three fifty"), "FL350");
    EXPECT_EQ(altitude("flight level one hundred"), "FL100");
    EXPECT_EQ(altitude("fl three five zero"), "FL350");
    EXPECT_EQ(altitude("flight level"), "");
}

TEST(SpokenBriefingPhrases, TheCaptainEndsTheBriefing) {
    EXPECT_TRUE(endsBriefingDictation("any questions"));
    EXPECT_TRUE(endsBriefingDictation("and that is all any questions"));
    EXPECT_TRUE(endsBriefingDictation("so questions"));
    EXPECT_TRUE(endsBriefingDictation("that's all"));
    EXPECT_TRUE(endsBriefingDictation("end of briefing"));
    EXPECT_FALSE(endsBriefingDictation("runway two seven left"));
    EXPECT_FALSE(endsBriefingDictation("if you have questions about the threats"));
    EXPECT_TRUE(cancelsBriefingDictation("cancel briefing"));
    EXPECT_FALSE(cancelsBriefingDictation("any questions"));
}
