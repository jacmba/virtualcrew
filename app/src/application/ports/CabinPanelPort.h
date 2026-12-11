#pragma once

namespace vc::app {

/**
 * The cabin panel of an aircraft that has one outside the simulator variables (driven port): the flight attendant panel
 * (FAP) of the Fenix A32X, reached through the gateway of the aircraft. Every call is asynchronous and fire-and-forget: a
 * panel that is not reachable is logged once by the adapter and never blocks the crew.
 */
class CabinPanelPort {
public:
    virtual ~CabinPanelPort() = default;

    /**
     * Presses (true) or releases (false) CABIN READY on the panel. The adapter keeps the wanted state and writes it when
     * the panel allows it (the button is only available when the cabin systems are powered).
     */
    virtual void setCabinReady(bool ready) = 0;
};

}  // namespace vc::app
