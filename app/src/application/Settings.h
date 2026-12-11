#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "domain/CrewTypes.h"

namespace vc::app {

/** How a crew button is pressed */
struct ButtonBinding {
    enum class Kind {
        None,
        /**
         * A simulator event: a custom SimConnect client event (e.g. "VirtualCrew.PRIMARY") that the user binds to a
         * joystick button in the MSFS controls, or an existing event of the simulator
         */
        SimEvent,
        /** A local variable set to 1 by another tool (e.g. a StreamDeck), reset to 0 by the crew */
        LocalVariable,
        /** A global keyboard shortcut, e.g. "Ctrl+Shift+F1" */
        Keyboard,
        /** A button of a game controller, value "<device>/<button>" */
        Joystick,
    };

    Kind kind = Kind::None;
    std::string value;

    bool operator==(const ButtonBinding&) const = default;
};

/** How the user gives his orders to the crew */
enum class OperationMode {
    /** With the primary and secondary buttons (default) */
    Button,
    /**
     * By voice: the captain says what the primary button would trigger. The primary button then toggles the hard mute
     * of the microphone, the secondary button keeps its function.
     */
    VoiceRecognition,
};

/** Name under which the SOP reads the SSR policy: 0 VATSIM, 1 IVAO (the index of the enumerator) */
inline constexpr std::string_view SSR_POLICY_VARIABLE = "VC:OPTION:ssrPolicy";

/** When the transponder is switched on and to standby (the TCAS follows the same rule for everybody: TA/RA at the line-up, STBY after landing): the practice of the online network the user flies on */
enum class SsrPolicy {
    /** Transponder ON before start, STBY at the parking */
    Vatsim,
    /** Transponder ON at the line-up, STBY after landing */
    Ivao,
};

/**
 * Bindings of the controls that the user sets for one aircraft only (e.g. another stick for the Airbus). A binding that
 * is not set falls back to the general one; one set with kind None disables that control for the aircraft.
 */
struct AircraftControls {
    std::optional<ButtonBinding> primary;
    std::optional<ButtonBinding> secondary;
    std::optional<ButtonBinding> softMute;

    [[nodiscard]] bool empty() const { return !primary && !secondary && !softMute; }
    bool operator==(const AircraftControls&) const = default;
};

/** User settings (value object) */
struct Settings {
    /** Seat of the user, who is the pilot flying. The virtual crew member takes the other seat. */
    domain::Seat userSeat = domain::Seat::Captain;
    /** Voice of the crew member in each seat, e.g. "male", "female" */
    std::string captainVoice = "male";
    std::string firstOfficerVoice = "female";
    /** Language of the voices: folder voices/<language>/, e.g. "en"; "en" if that one is not installed */
    std::string voiceLanguage = "en";
    /** 0 to 1 */
    double volume = 1.0;
    /** The cabin crew (flight attendant) takes part in the flight: interphone calls, boarding and cabin announcements */
    bool cabinCrew = true;
    /** Volume of the cabin announcements relative to `volume`, 0 to 1: heard through the cockpit door */
    double cabinVolume = 0.6;
    /** Flight attendant: "female" or "male" (voice "attendant-female" / "attendant-male") */
    std::string attendantVoice = "female";
    /** The dispatcher brings the load sheet before the departure (independent of the cabin crew) */
    bool dispatcher = true;
    /**
     * SimBrief username (or pilot id) whose latest OFP completes the load sheet (trip fuel, landing weight...); empty:
     * the feature is off and nothing is ever sent to SimBrief
     */
    std::string simbriefUsername;
    /** The application starts hidden in the system tray */
    bool startMinimized = true;
    /** The application closes when the simulator exits (as the add-ons started by exe.xml) */
    bool closeWithSimulator = true;
    ButtonBinding primaryButton{ButtonBinding::Kind::SimEvent, "VirtualCrew.PRIMARY"};
    ButtonBinding secondaryButton{ButtonBinding::Kind::SimEvent, "VirtualCrew.SECONDARY"};
    OperationMode operationMode = OperationMode::Button;
    /**
     * Voice recognition: while this button or key is held (the push-to-talk of the ATC network client) the microphone is
     * soft muted. It is only observed, never taken from the other application. Kind None, Keyboard or Joystick.
     */
    ButtonBinding softMuteButton{ButtonBinding::Kind::None, ""};
    /** Voice recognition: name of the audio input device, empty for the system default */
    std::string audioInputDevice;
    /** Options of the aircraft modules, by module id then option key, value = choice key */
    std::map<std::string, std::map<std::string, std::string>> aircraftOptions;
    /** Practice of the online network, the same for every aircraft */
    SsrPolicy ssrPolicy = SsrPolicy::Vatsim;
    /** Control bindings that override the general ones, by module id (an aircraft without an entry uses the general) */
    std::map<std::string, AircraftControls> aircraftControls;

    /** Voice (recordings folder) of the flight attendant */
    [[nodiscard]] std::string attendantVoiceName() const {
        return "attendant-" + (attendantVoice == "male" ? std::string("male") : std::string("female"));
    }
    /** Voice (recordings folder) of the dispatcher */
    [[nodiscard]] static std::string dispatcherVoiceName() { return "dispatcher"; }
    [[nodiscard]] domain::Seat virtualSeat() const { return domain::otherSeat(userSeat); }
    [[nodiscard]] const std::string& voiceOf(domain::Seat seat) const {
        return seat == domain::Seat::Captain ? captainVoice : firstOfficerVoice;
    }

    bool operator==(const Settings&) const = default;
};

/** The bindings in force for an aircraft: the override of the aircraft where there is one, else the general binding */
struct EffectiveBindings {
    ButtonBinding primary;
    ButtonBinding secondary;
    ButtonBinding softMute;
    /** Whether each one comes from the override of the aircraft */
    bool primaryOverridden = false;
    bool secondaryOverridden = false;
    bool softMuteOverridden = false;

    bool operator==(const EffectiveBindings&) const = default;
};

/** `moduleId` empty or without overrides: the general bindings */
[[nodiscard]] inline EffectiveBindings effectiveBindings(const Settings& settings, std::string_view moduleId) {
    EffectiveBindings effective{settings.primaryButton, settings.secondaryButton, settings.softMuteButton};
    if (moduleId.empty()) {
        return effective;
    }
    const auto it = settings.aircraftControls.find(std::string(moduleId));
    if (it == settings.aircraftControls.end()) {
        return effective;
    }
    const auto pick = [](const std::optional<ButtonBinding>& override, ButtonBinding& target, bool& overridden) {
        if (override) {
            target = *override;
            overridden = true;
        }
    };
    pick(it->second.primary, effective.primary, effective.primaryOverridden);
    pick(it->second.secondary, effective.secondary, effective.secondaryOverridden);
    pick(it->second.softMute, effective.softMute, effective.softMuteOverridden);
    return effective;
}

/** The settings as the session applies them to an aircraft: the general ones with its control overrides */
[[nodiscard]] inline Settings effectiveSettings(const Settings& settings, std::string_view moduleId) {
    Settings effective = settings;
    const EffectiveBindings bindings = effectiveBindings(settings, moduleId);
    effective.primaryButton = bindings.primary;
    effective.secondaryButton = bindings.secondary;
    effective.softMuteButton = bindings.softMute;
    return effective;
}

}  // namespace vc::app
