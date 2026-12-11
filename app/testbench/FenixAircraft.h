#pragma once

#include "application/ports/CabinPanelPort.h"
#include "application/ports/VirtualPurserPort.h"

namespace vc::testbench {

class SimulatedAircraft;

/**
 * Sets the simulated aircraft as a parked, cold and dark Fenix A320 (CFM) on the ramp, loaded (fuel, payload, load
 * sheet data): batteries, ADIRS, APU, lights and signs off, the GPU connected (EXT PWR AVAIL), ENG MODE at NORM, gear down, flaps up, speedbrake retracted.
 * The Fenix L-vars hold the position meanings of aircraft/a32x/A32xVariables.h. The timeline and the interactive
 * testbench (--aircraft a32x) start from it.
 */
void initializeParkedFenix(SimulatedAircraft& simulator, bool night = false);

/**
 * The FAP of the Fenix without a network: CABIN READY and the virtual purser switch are variables of the simulated aircraft
 * ("SIM:FENIX CABIN READY", "SIM:FENIX VIRTUAL PURSER"), so the timeline shows them as it shows the other state changes.
 */
class SimulatedCabinPanel final : public app::CabinPanelPort, public app::VirtualPurserPort {
public:
    static constexpr const char* CABIN_READY = "SIM:FENIX CABIN READY";
    static constexpr const char* VIRTUAL_PURSER = "SIM:FENIX VIRTUAL PURSER";

    explicit SimulatedCabinPanel(SimulatedAircraft& simulator) : simulator_(simulator) {}

    void setCabinReady(bool ready) override;
    /** The purser is one setting of the simulated aircraft, "virtual_purser" */
    void readVirtualPurser(ReadDone done) override;
    void writeVirtualPurser(std::vector<app::PurserSetting> settings, WriteDone done) override;
    bool writeVirtualPurserBlocking(const std::vector<app::PurserSetting>& settings, int timeoutMs) override;

private:
    SimulatedAircraft& simulator_;
};

}  // namespace vc::testbench
