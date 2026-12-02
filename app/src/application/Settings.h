#pragma once

#include <map>
#include <string>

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

/** User settings (value object) */
struct Settings {
    /** Seat of the user, who is the pilot flying. The virtual crew member takes the other seat. */
    domain::Seat userSeat = domain::Seat::Captain;
    /** Voice of the crew member in each seat, e.g. "male", "female" */
    std::string captainVoice = "male";
    std::string firstOfficerVoice = "female";
    /** 0 to 1 */
    double volume = 1.0;
    /** The application starts hidden in the system tray */
    bool startMinimized = true;
    /** The application closes when the simulator exits (as the add-ons started by exe.xml) */
    bool closeWithSimulator = true;
    ButtonBinding primaryButton{ButtonBinding::Kind::SimEvent, "VirtualCrew.PRIMARY"};
    ButtonBinding secondaryButton{ButtonBinding::Kind::SimEvent, "VirtualCrew.SECONDARY"};
    /** Options of the aircraft modules, by module id then option key, value = choice key */
    std::map<std::string, std::map<std::string, std::string>> aircraftOptions;

    [[nodiscard]] domain::Seat virtualSeat() const { return domain::otherSeat(userSeat); }
    [[nodiscard]] const std::string& voiceOf(domain::Seat seat) const {
        return seat == domain::Seat::Captain ? captainVoice : firstOfficerVoice;
    }

    bool operator==(const Settings&) const = default;
};

}  // namespace vc::app
