#include "application/crew/AutoflightReadback.h"

#include <cstdio>
#include <cstdlib>

namespace vc::app::crew {

using domain::AutoflightKind;
using domain::AutoflightMode;
using domain::PhraseId;

namespace {

void append(std::vector<PhraseId>& target, const std::vector<PhraseId>& parts) {
    target.insert(target.end(), parts.begin(), parts.end());
}

std::string padded(int value, std::size_t width) {
    std::string text = std::to_string(std::abs(value));
    while (text.size() < width) {
        text.insert(text.begin(), '0');
    }
    return text;
}

std::vector<PhraseId> modeReadback(AutoflightMode mode) {
    switch (mode) {
        case AutoflightMode::Approach: return {"afApproach", "afSet"};
        case AutoflightMode::Localizer: return {"afLocalizer", "afSet"};
        case AutoflightMode::AutopilotOn: return {"afAutopilot", "afEngaged"};
        case AutoflightMode::AutopilotOff: return {"afAutopilot", "respOff"};
        case AutoflightMode::AutothrottleOn: return {"afAutothrottle", "respArmed"};
        case AutoflightMode::AutothrottleOff: return {"afAutothrottle", "respOff"};
        case AutoflightMode::Lnav: return {"afLnav", "afSet"};
        case AutoflightMode::Vnav: return {"afVnav", "afSet"};
        case AutoflightMode::LevelChange: return {"afLevelChange", "afSet"};
        case AutoflightMode::HeadingSelect: return {"afHeadingSelect", "afSet"};
        case AutoflightMode::VerticalSpeedMode: return {"afVerticalSpeedMode", "afSet"};
        case AutoflightMode::Autopilot1On: return {"afAutopilotOne", "afEngaged"};
        case AutoflightMode::Autopilot1Off: return {"afAutopilotOne", "respOff"};
        case AutoflightMode::Autopilot2On: return {"afAutopilotTwo", "afEngaged"};
        case AutoflightMode::Autopilot2Off: return {"afAutopilotTwo", "respOff"};
        case AutoflightMode::ManagedSpeed: return {"afManagedSpeed", "afSet"};
        case AutoflightMode::SelectedSpeed: return {"afSelectedSpeed", "afSet"};
        case AutoflightMode::ManagedHeading: return {"afManagedHeading", "afSet"};
        case AutoflightMode::SelectedHeading: return {"afSelectedHeading", "afSet"};
        case AutoflightMode::ManagedAltitude: return {"afManagedAltitude", "afSet"};
        case AutoflightMode::OpenClimb: return {"afOpenClimb", "afSet"};
        case AutoflightMode::OpenDescent: return {"afOpenDescent", "afSet"};
        case AutoflightMode::Expedite: return {"afExpedite", "afEngaged"};
    }
    return {};
}

const char* modeName(AutoflightMode mode) {
    switch (mode) {
        case AutoflightMode::Approach: return "APP";
        case AutoflightMode::Localizer: return "LOC";
        case AutoflightMode::AutopilotOn: return "autopilot on";
        case AutoflightMode::AutopilotOff: return "autopilot off";
        case AutoflightMode::AutothrottleOn: return "autothrottle arm";
        case AutoflightMode::AutothrottleOff: return "autothrottle off";
        case AutoflightMode::Lnav: return "LNAV";
        case AutoflightMode::Vnav: return "VNAV";
        case AutoflightMode::LevelChange: return "LVL CHG";
        case AutoflightMode::HeadingSelect: return "HDG SEL";
        case AutoflightMode::VerticalSpeedMode: return "V/S";
        case AutoflightMode::Autopilot1On: return "AP1 on";
        case AutoflightMode::Autopilot1Off: return "AP1 off";
        case AutoflightMode::Autopilot2On: return "AP2 on";
        case AutoflightMode::Autopilot2Off: return "AP2 off";
        case AutoflightMode::ManagedSpeed: return "managed speed (push)";
        case AutoflightMode::SelectedSpeed: return "selected speed (pull)";
        case AutoflightMode::ManagedHeading: return "managed heading (push)";
        case AutoflightMode::SelectedHeading: return "selected heading (pull)";
        case AutoflightMode::ManagedAltitude: return "managed altitude (push)";
        case AutoflightMode::OpenClimb: return "open climb (pull)";
        case AutoflightMode::OpenDescent: return "open descent (pull)";
        case AutoflightMode::Expedite: return "expedite";
    }
    return "";
}

}  // namespace

std::vector<PhraseId> autoflightReadback(const domain::AutoflightOrder& order) {
    std::vector<PhraseId> parts;
    switch (order.kind) {
        case AutoflightKind::Altitude:
            if (order.flightLevel) {
                parts.emplace_back("numFlightLevel");
                append(parts, domain::phrases::digits(padded(order.value / 100, 3)));
            } else {
                parts.emplace_back("afAltitude");
                append(parts, domain::phrases::number(order.value));
            }
            parts.emplace_back("afSet");
            break;
        case AutoflightKind::Heading:
            parts.emplace_back("afHeading");
            append(parts, domain::phrases::digits(padded(order.value, 3)));
            parts.emplace_back("afSet");
            break;
        case AutoflightKind::Speed:
            parts.emplace_back("afSpeed");
            append(parts, domain::phrases::digits(padded(order.value, 3)));
            parts.emplace_back("afSet");
            break;
        case AutoflightKind::Mach: {
            parts.emplace_back("afMach");
            parts.emplace_back("afPoint");
            std::string digits = padded(order.value, 2);
            if (digits.back() == '0') {
                digits.pop_back();  // .80 is "point eight"
            }
            append(parts, domain::phrases::digits(digits));
            parts.emplace_back("afSet");
            break;
        }
        case AutoflightKind::VerticalSpeed:
            parts.emplace_back("afVerticalSpeed");
            if (order.value != 0) {
                parts.emplace_back(order.value < 0 ? "afMinus" : "afPlus");
            }
            append(parts, domain::phrases::number(std::abs(order.value)));
            parts.emplace_back("afSet");
            break;
        case AutoflightKind::Mode: parts = modeReadback(order.mode); break;
    }
    return parts;
}

domain::Utterances autoflightReadbackSpeech(const domain::AutoflightOrder& order, domain::Gestures gestures) {
    auto speech = domain::phrases::say(domain::CrewRole::PilotMonitoring, autoflightReadback(order));
    if (!speech.empty() && !gestures.empty()) {
        speech.front().actions = std::move(gestures);
    }
    return speech;
}

std::string describeAutoflight(const domain::AutoflightOrder& order) {
    char text[64];
    switch (order.kind) {
        case AutoflightKind::Altitude:
            if (order.flightLevel) {
                std::snprintf(text, sizeof text, "FL%03d", order.value / 100);
            } else {
                std::snprintf(text, sizeof text, "altitude %d ft", order.value);
            }
            return text;
        case AutoflightKind::Heading: std::snprintf(text, sizeof text, "heading %03d", order.value); return text;
        case AutoflightKind::Speed: std::snprintf(text, sizeof text, "speed %d kt", order.value); return text;
        case AutoflightKind::Mach: std::snprintf(text, sizeof text, "mach .%02d", order.value); return text;
        case AutoflightKind::VerticalSpeed: std::snprintf(text, sizeof text, "vertical speed %+d ft/min", order.value); return text;
        case AutoflightKind::Mode: return modeName(order.mode);
    }
    return {};
}

}  // namespace vc::app::crew
