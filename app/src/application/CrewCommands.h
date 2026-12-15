#pragma once

#include <string>
#include <vector>

#include "application/AircraftRegistry.h"
#include "application/CrewStatusView.h"
#include "application/LoadSheetRecord.h"
#include "application/Settings.h"
#include "domain/Sop.h"

namespace vc::app {

/**
 * Commands of the crew (write side). Driving adapters (UI, web panel, buttons, testbench) call them; they are queued
 * and executed at the next tick with a consistent aircraft state. The outcome is visible in the read model.
 */
class CrewCommands {
public:
    virtual ~CrewCommands() = default;

    /** In Voice recognition mode: toggles the hard mute of the microphone instead */
    virtual void pressPrimary() = 0;
    virtual void pressSecondary() = 0;
    /** Starts a flight with the cockpit preparation */
    virtual void startFlight() = 0;
    virtual void performBriefing(domain::BriefingKind kind, domain::BriefingValues values) = 0;
    /**
     * What the captain has typed or chosen in the open briefing form so far: only the fields he touched, with a value
     * (the defaults of the form are not part of it). They have precedence over a briefing said aloud, which fills the
     * other fields only. A new draft replaces the previous one; empty clears it. The draft stays when the form is
     * closed without performing (the web page, the EFB app or the window opened again shows it: see
     * CrewQueries::briefingFields). Performing the briefing, resetting the flight, starting a new one or changing the
     * aircraft clears it.
     */
    virtual void setBriefingDraft(domain::BriefingKind kind, domain::BriefingValues typed) = 0;
    virtual void resetFlight() = 0;
    /** Forces the flight phase one step back or forward in the SOP (e.g. after restarting the app mid-flight) */
    virtual void previousPhase() = 0;
    virtual void nextPhase() = 0;
    /** Speeds up the preflight countdown, or back to the normal speed */
    virtual void togglePreflightAcceleration() = 0;
    virtual void updateSettings(Settings settings) = 0;
    /** Executes a test action of the active aircraft module */
    virtual void runTestAction(const std::string& id) = 0;
    /**
     * A text field of the briefing form has (or no longer has) the focus, in the web panel. Written to the local
     * variable L:VCREW_INPUT_FOCUS (0 none, 1 text, 2 numeric) so the host panel keeps the keys from the sim bindings.
     * It falls back to 0 if not refreshed within INPUT_FOCUS_TIMEOUT_MS.
     */
    virtual void setInputFocus(bool focused, bool numeric) = 0;
    /**
     * The captain signs the load sheet with his name (ignored if there is no sheet, it is signed already or the name is
     * empty). Five seconds later the dispatcher thanks him.
     */
    virtual void signLoadSheet(std::string captainName) = 0;
    /** Opens the load sheet window in the simulator again (EFB button), to sign it or, once signed, to read it */
    virtual void openLoadSheet() = 0;
    /** Shows the window of the application (e.g. from the panel in the simulator) */
    virtual void showWindow() = 0;
};

/** Queries of the crew (read side) */
class CrewQueries {
public:
    virtual ~CrewQueries() = default;

    [[nodiscard]] virtual const CrewStatusView& status() const = 0;
    [[nodiscard]] virtual const Settings& settings() const = 0;
    /** Modules of the supported aircraft (for the options of the settings) */
    [[nodiscard]] virtual const AircraftRegistry& aircraftModules() const = 0;
    /** Test actions of the active module, empty if none */
    [[nodiscard]] virtual std::vector<TestAction> testActions() const = 0;
    /** The load sheet delivered in this flight, nullopt before the dispatcher came */
    [[nodiscard]] virtual const std::optional<LoadSheetRecord>& loadSheet() const = 0;
    /**
     * Fields of the briefing with the value the form shows: the default of the aircraft, over it the values of the last
     * briefing performed and of the one being said, over them what the captain typed (`typed`); empty if no module is active
     */
    [[nodiscard]] virtual std::vector<BriefingField> briefingFields(domain::BriefingKind kind) const = 0;
    /** Audio input devices the speech recognizer can listen to (names), empty if there is none or no recognizer */
    [[nodiscard]] virtual std::vector<std::string> audioInputDevices() const { return {}; }

    virtual void addObserver(StatusObserver* observer) = 0;
    virtual void removeObserver(StatusObserver* observer) = 0;
};

}  // namespace vc::app
