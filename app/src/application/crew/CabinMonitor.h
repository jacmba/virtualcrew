#pragma once

#include <memory>
#include <optional>

#include "application/crew/CabinFacts.h"
#include "application/crew/PreflightTiming.h"
#include "domain/Sop.h"

namespace vc::app::crew {

/** Time after the PA to the cabin crew to the call "doors armed" on the interphone, in milliseconds */
inline constexpr domain::TimeMs DOORS_ARMED_DELAY_MS = 12000;
/** Time after the doors are closed to the jetway being sent away, in milliseconds */
inline constexpr domain::TimeMs JETWAY_REMOVAL_DELAY_MS = 6000;
/**
 * Preflight elapsed time of the boarding request (about 20 minutes before the end of the cockpit preparation), for the
 * reference preflight of 30 minutes: it scales with the preflight of the aircraft (scaledPreflightTime)
 */
inline constexpr domain::TimeMs CABIN_READY_AT_MS = 5 * 60 * 1000;
/** Preflight elapsed time of the boarding announcement (about 5 minutes before the end), scaled like the above */
inline constexpr domain::TimeMs BOARDING_WELCOME_AT_MS = 20 * 60 * 1000;

/**
 * The flight attendant during the flight (setting "Cabin crew"): interphone calls to the cockpit with the answers of
 * the pilots, and announcements to the cabin, each once per flight:
 *
 * 1. Preflight, 5 minutes in (of a 30 minute preflight, the times scale with the aircraft's): door knock, "the cabin is ready, may we start boarding?", the captain approves.
 * 2. Preflight, 20 minutes in: boarding announcement (PA).
 * 3. Cockpit preparation done (CabinSnapshot::cockpitPreparationDone): the doors are closed (if any is open: key event CLOSE_AIRCRAFT_DOORS) and, 6 s later,
 *    the jetway is sent away (TOGGLE_JETWAY, only if a door was open: a toggle must not request a jetway); then the PA
 *    "doors to automatic and cross-check", and 12 s after it the interphone call "doors are armed and cross-checked"
 *    and the captain thanks. The boarding stairs are not touched (see CabinMonitor.cpp).
 * 4. First engine start: the safety demonstration (PA) and, at night, the dimmed cabin lights.
 * 5. Taxiing (or at the holding point) once the demonstration is over: "cabin secure for takeoff" on the interphone,
 *    the first officer thanks and tells the captain.
 * 6. Climb passing 10000 ft: seat belt advice. 7. Cruise or above 25000 ft: in-flight service. 8. Descent below 20000
 *    ft: descent announcement. 10. After landing, flaps up, below 30 kt: welcome at the destination (PA).
 * 9. Gear down on the approach: the first officer announces "landing in two minutes" (again on a new approach).
 *
 * The announcements to the cabin are played on the cabin channel in parallel: the crew does not wait for them. With
 * the setting off (the variable domain::session::CabinCrewEnabled is 0) nothing happens.
 *
 * The monitor is the same on every aircraft: the timings and the dialogue are here, the facts that trigger them come
 * from the `CabinFacts` of the aircraft module.
 */
class CabinMonitor final : public domain::CalloutMonitor {
public:
    explicit CabinMonitor(std::shared_ptr<const CabinFacts> facts);

    domain::CrewOutput update(const domain::SopContext& context) override;
    void reset() override;

private:
    std::shared_ptr<const CabinFacts> facts_;
    bool cabinReady_ = false;
    bool boardingWelcome_ = false;
    bool doorsArm_ = false;
    std::optional<domain::TimeMs> doorsArmedAt_;
    std::optional<domain::TimeMs> jetwayAwayAt_;
    bool safetyDemo_ = false;
    bool cabinSecure_ = false;
    bool seatbeltAdvice_ = false;
    bool serviceStart_ = false;
    bool descent_ = false;
    bool landingTwoMinutes_ = false;
    bool arrival_ = false;
    bool takeoffDone_ = false;
    bool landed_ = false;
};

}  // namespace vc::app::crew
