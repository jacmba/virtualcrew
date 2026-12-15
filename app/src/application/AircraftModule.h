#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "application/ports/SimulatorPort.h"
#include "domain/Autoflight.h"
#include "domain/Sop.h"

namespace vc::app {

/** An option of an aircraft module shown in the settings, e.g. the SSR policy */
struct AircraftOption {
    struct Choice {
        std::string key;
        std::string label;
    };

    std::string key;
    std::string label;
    std::vector<Choice> choices;
    /** Key of the default choice */
    std::string defaultChoice;
};

/** A cockpit action that can be tested from the settings, e.g. "Landing lights ON" */
struct TestAction {
    std::string id;
    std::string label;
    domain::CockpitActions actions;
};

/** A field of a briefing form, e.g. {"runway", "Runway", "27L"} */
struct BriefingField {
    /** Text: free text shown in upper case. Number: digits only. Choice: one of `choices` */
    enum class Type { Text, Number, Choice };

    std::string key;
    std::string label;
    /** Default value, may come from the aircraft (FMS) */
    std::string defaultValue;
    Type type = Type::Text;
    /** Options of a Choice field */
    std::vector<std::string> choices;
    /** A Number field accepts a leading minus */
    bool allowNegative = false;
    /** The value is what the captain typed or chose (a draft of the form), not a default or a performed value */
    bool typed = false;
};

/**
 * Support of one aircraft (factory of its bounded context): how it is detected, what is read, its SOP and its options.
 * Registered in the composition root; adding an aircraft does not change the core.
 */
class AircraftModule {
public:
    virtual ~AircraftModule() = default;

    /** e.g. "b38m" */
    [[nodiscard]] virtual std::string id() const = 0;
    /** e.g. "Boeing 737 MAX 8 (Asobo)" */
    [[nodiscard]] virtual std::string displayName() const = 0;
    [[nodiscard]] virtual bool matches(const AircraftIdentity& aircraft) const = 0;

    /** Variables read by the SOP */
    [[nodiscard]] virtual std::vector<VariableSpec> variables() const = 0;
    [[nodiscard]] virtual std::unique_ptr<domain::Sop> createSop() const = 0;

    [[nodiscard]] virtual std::vector<AircraftOption> options() const { return {}; }
    [[nodiscard]] virtual std::vector<TestAction> testActions() const { return {}; }
    [[nodiscard]] virtual std::vector<BriefingField> briefingFields(domain::BriefingKind kind,
                                                                    const domain::VariableReader& aircraft) const {
        (void)kind;
        (void)aircraft;
        return {};
    }
    /** The module can understand a briefing said aloud (see parseSpokenBriefing) */
    [[nodiscard]] virtual bool understandsSpokenBriefing() const { return false; }
    /**
     * The values of the briefing form that a briefing said by the captain contains (key of the field -> value as the
     * form writes it); `transcript` is what the recognizer heard in free dictation, in the `language` of the voice
     * ("en", "es"; a language the module does not know is understood as English). Everything it does not recognize is
     * ignored.
     */
    [[nodiscard]] virtual domain::BriefingValues parseSpokenBriefing(domain::BriefingKind kind,
                                                                     std::string_view transcript,
                                                                     std::string_view language) const {
        (void)kind;
        (void)transcript;
        (void)language;
        return {};
    }
    /** The aircraft is in the air (the simulator says so: unknown counts as on the ground) */
    [[nodiscard]] virtual bool airborne(const domain::VariableReader& aircraft) const {
        return aircraft.read("A:SIM ON GROUND") == 0.0;
    }
    /** The gear lever is selected up (known and up): from then on the captain may give orders for the panel while flying the climb */
    [[nodiscard]] virtual bool gearSelectedUp(const domain::VariableReader& aircraft) const {
        (void)aircraft;
        return false;
    }
    /** The module sets the FCU / MCP for the orders said aloud (see planAutoflight) */
    [[nodiscard]] virtual bool understandsAutoflight() const { return false; }
    /**
     * The gestures that carry out an order of the pilot flying on the panel of this aircraft, from what the panel shows
     * now (the encoders are stepped from the displayed value), or why it cannot be done (the mode does not exist, the
     * value cannot be dialled). An accepted plan without gestures: the panel already shows it. Asked again some seconds
     * after the gestures, for the value orders, to correct what the knobs missed: `correction` is then true, and only
     * the values are put right (a knob is not pulled or a mode button pressed a second time).
     */
    [[nodiscard]] virtual domain::AutoflightPlan planAutoflight(const domain::AutoflightOrder& order,
                                                                const domain::VariableReader& aircraft,
                                                                bool correction = false) const {
        (void)order;
        (void)aircraft;
        (void)correction;
        return domain::AutoflightPlan::reject("this aircraft has no autopilot orders by voice");
    }
};

/** Name under which the SOP reads an option: the index of the selected choice, e.g. "VC:OPTION:ssrPolicy" */
inline std::string optionVariable(const std::string& key) {
    return "VC:OPTION:" + key;
}

}  // namespace vc::app
