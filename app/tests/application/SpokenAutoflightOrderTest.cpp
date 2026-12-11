// The orders of the captain for the FCU / MCP: what the words mean, what the first officer reads back, what the
// recognizer is asked to listen for.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>

#include "application/crew/AutoflightReadback.h"
#include "application/voice/SpokenAutoflightOrder.h"

using namespace vc;
using app::SpokenAutoflight;
using domain::AutoflightKind;
using domain::AutoflightMode;

namespace {

SpokenAutoflight en(std::string_view text) {
    return app::parseSpokenAutoflightOrder(text, "en");
}

SpokenAutoflight es(std::string_view text) {
    return app::parseSpokenAutoflightOrder(text, "es");
}

void expectOrder(const SpokenAutoflight& spoken, AutoflightKind kind, int value) {
    ASSERT_EQ(spoken.result, SpokenAutoflight::Result::Order) << spoken.reason;
    EXPECT_EQ(spoken.order.kind, kind);
    EXPECT_EQ(spoken.order.value, value);
}

void expectMode(const SpokenAutoflight& spoken, AutoflightMode mode) {
    ASSERT_EQ(spoken.result, SpokenAutoflight::Result::Order) << spoken.reason;
    EXPECT_EQ(spoken.order.kind, AutoflightKind::Mode);
    EXPECT_EQ(spoken.order.mode, mode);
}

std::string readback(const SpokenAutoflight& spoken) {
    std::string text;
    for (const auto& id : app::crew::autoflightReadback(spoken.order)) {
        text += (text.empty() ? "" : " ") + std::string(id);
    }
    return text;
}

}  // namespace

TEST(SpokenAutoflightOrderTest, HeadingInDigitsAndNaturalNumbers) {
    expectOrder(en("heading two seven zero"), AutoflightKind::Heading, 270);
    expectOrder(en("set heading zero nine zero"), AutoflightKind::Heading, 90);
    expectOrder(en("heading niner zero"), AutoflightKind::Heading, 90);
    expectOrder(en("turn left heading one eight zero"), AutoflightKind::Heading, 180);
    expectOrder(en("turn right heading three six zero"), AutoflightKind::Heading, 360);
    expectOrder(en("heading two hundred seventy"), AutoflightKind::Heading, 270);
}

TEST(SpokenAutoflightOrderTest, AltitudeAndFlightLevel) {
    expectOrder(en("set altitude five thousand"), AutoflightKind::Altitude, 5000);
    expectOrder(en("altitude one zero thousand"), AutoflightKind::Altitude, 10000);
    expectOrder(en("altitude five thousand five hundred"), AutoflightKind::Altitude, 5500);
    expectOrder(en("altitude three thousand"), AutoflightKind::Altitude, 3000);
    const auto level = en("flight level one two zero");
    expectOrder(level, AutoflightKind::Altitude, 12000);
    EXPECT_TRUE(level.order.flightLevel);
    EXPECT_FALSE(en("altitude five thousand").order.flightLevel);
}

TEST(SpokenAutoflightOrderTest, SpeedMachAndVerticalSpeed) {
    expectOrder(en("speed two five zero"), AutoflightKind::Speed, 250);
    expectOrder(en("set speed one eight zero"), AutoflightKind::Speed, 180);
    expectOrder(en("mach point seven eight"), AutoflightKind::Mach, 78);
    expectOrder(en("set mach point eight"), AutoflightKind::Mach, 80);
    expectOrder(en("vertical speed minus one thousand"), AutoflightKind::VerticalSpeed, -1000);
    expectOrder(en("vertical speed plus one five hundred"), AutoflightKind::VerticalSpeed, 1500);
    expectOrder(en("vertical speed minus eight hundred"), AutoflightKind::VerticalSpeed, -800);
}

TEST(SpokenAutoflightOrderTest, ModesOfBothAircraft) {
    expectMode(en("l nav"), AutoflightMode::Lnav);
    expectMode(en("v nav"), AutoflightMode::Vnav);
    expectMode(en("level change"), AutoflightMode::LevelChange);
    expectMode(en("heading select"), AutoflightMode::HeadingSelect);
    expectMode(en("approach"), AutoflightMode::Approach);
    expectMode(en("autopilot on"), AutoflightMode::AutopilotOn);
    expectMode(en("autopilot off"), AutoflightMode::AutopilotOff);
    expectMode(en("managed speed"), AutoflightMode::ManagedSpeed);
    expectMode(en("selected heading"), AutoflightMode::SelectedHeading);
    expectMode(en("open climb"), AutoflightMode::OpenClimb);
    expectMode(en("open descent"), AutoflightMode::OpenDescent);
    expectMode(en("expedite"), AutoflightMode::Expedite);
}

TEST(SpokenAutoflightOrderTest, OutOfRangeValuesAreInvalidWithAReason) {
    for (const auto* text : {"heading four zero zero", "altitude fifty five thousand", "speed nine zero", "speed four five zero",
                             "vertical speed plus seven thousand"}) {
        const auto spoken = en(text);
        EXPECT_EQ(spoken.result, SpokenAutoflight::Result::Invalid) << text;
        EXPECT_FALSE(spoken.reason.empty()) << text;
    }
}

TEST(SpokenAutoflightOrderTest, OtherWordsAreNotOrders) {
    EXPECT_EQ(en("before start checklist").result, SpokenAutoflight::Result::NotAnOrder);
    EXPECT_EQ(en("checked").result, SpokenAutoflight::Result::NotAnOrder);
    EXPECT_EQ(en("").result, SpokenAutoflight::Result::NotAnOrder);
}

TEST(SpokenAutoflightOrderTest, SpanishValuesAndTheEnglishFormsOfTheSpanishVoice) {
    expectOrder(es("rumbo dos siete cero"), AutoflightKind::Heading, 270);
    expectOrder(es("rombo uno ocho cero"), AutoflightKind::Heading, 180);
    expectOrder(es("altitud cinco mil"), AutoflightKind::Altitude, 5000);
    const auto level = es("nivel de vuelo uno dos cero");
    expectOrder(level, AutoflightKind::Altitude, 12000);
    EXPECT_TRUE(level.order.flightLevel);
    expectOrder(es("velocidad doscientos cincuenta"), AutoflightKind::Speed, 250);
    expectOrder(es("mach punto siete ocho"), AutoflightKind::Mach, 78);
    expectOrder(es("velocidad vertical menos mil"), AutoflightKind::VerticalSpeed, -1000);
    expectOrder(es("heading two seven zero"), AutoflightKind::Heading, 270);
    expectMode(es("level change"), AutoflightMode::LevelChange);
}

TEST(SpokenAutoflightOrderTest, TheReadbackIsMadeOfTheNumberPhrases) {
    EXPECT_EQ(readback(en("heading two seven zero")), "afHeading numTwo numSeven numZero afSet");
    EXPECT_EQ(readback(en("altitude five thousand")), "afAltitude numFive numThousand afSet");
    EXPECT_EQ(readback(en("flight level one two zero")), "numFlightLevel numOne numTwo numZero afSet");
    EXPECT_EQ(readback(en("mach point seven eight")), "afMach afPoint numSeven numEight afSet");
    EXPECT_EQ(readback(en("vertical speed minus one thousand")), "afVerticalSpeed afMinus numOne numThousand afSet");
    EXPECT_EQ(readback(en("l nav")), "afLnav afSet");
    EXPECT_EQ(readback(en("autopilot on")), "afAutopilot afEngaged");
}

TEST(SpokenAutoflightOrderTest, EveryPhraseOfTheGrammarIsUnderstoodAsAnOrder) {
    for (const std::string language : {"en", "es"}) {
        const auto phrases = app::autoflightOrderPhrases(language);
        EXPECT_GT(phrases.size(), 1000u);
        std::set<std::string> distinct(phrases.begin(), phrases.end());
        EXPECT_EQ(distinct.size(), phrases.size()) << "repeated phrases in " << language;
        for (const auto& phrase : phrases) {
            EXPECT_EQ(app::parseSpokenAutoflightOrder(phrase, language).result, SpokenAutoflight::Result::Order)
                << language << ": " << phrase;
        }
    }
    for (const auto& phrase : app::autoflightModePhrases()) {
        EXPECT_EQ(en(phrase).result, SpokenAutoflight::Result::Order) << phrase;
    }
}

TEST(SpokenAutoflightOrderTest, TheGrammarOffersTheLimitsAndNothingBeyond) {
    const auto phrases = app::autoflightOrderPhrases("en");
    const auto has = [&](const char* text) { return std::find(phrases.begin(), phrases.end(), text) != phrases.end(); };
    EXPECT_TRUE(has("heading three six zero"));
    EXPECT_TRUE(has("altitude four nine thousand"));
    EXPECT_TRUE(has("speed three nine nine"));
    EXPECT_FALSE(has("heading three six one"));
    EXPECT_FALSE(has("speed three zero zero zero"));
}
