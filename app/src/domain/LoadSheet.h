#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vc::domain {

/** Phrase said by the dispatcher when he brings the load sheet: the application opens the sheet when it starts */
inline constexpr std::string_view LOAD_SHEET_PHRASE = "dispatcherLoadSheet";
/** Captain answers the dispatcher greeting (queued right after the load sheet line) */
inline constexpr std::string_view LOAD_SHEET_ACK_PHRASE = "thankYou";
/** The dispatcher thanks the captain, and the captain answers, this long after the signature (the window closes) */
inline constexpr std::string_view LOAD_SHEET_THANKS_PHRASE = "dispatcherThanks";
inline constexpr std::string_view LOAD_SHEET_REPLY_PHRASE = "thanksSeeYou";
inline constexpr long long LOAD_SHEET_THANKS_DELAY_MS = 5000;

/** A zone of the payload: a passenger cabin section or a cargo hold, as the simulator names its payload stations */
struct LoadSheetZone {
    std::string name;
    double weightKg = 0.0;
    /** Passengers of the zone (passenger sections only, 0 for a hold) */
    int pax = 0;
};

/**
 * The FINAL load sheet the dispatcher brings: a snapshot of what the simulator tells about the weights and the balance
 * of the aircraft. A value the simulator does not give is nullopt, never invented (the sheet prints "----").
 * Weights in kilograms, the balance in percent of the mean aerodynamic chord.
 */
struct LoadSheet {
    /** Registration, airline and flight number: those of the SimBrief OFP if there is one, else (ATC ID...) as set in the simulator */
    std::optional<std::string> registration;
    std::optional<std::string> airline;
    std::optional<std::string> flightNumber;
    /** Aircraft type as printed, e.g. "B737-8" */
    std::string aircraftType;
    /** Date (zulu) and time of the sheet, minutes since midnight */
    std::optional<int> year;
    std::optional<int> month;
    std::optional<int> day;
    std::optional<int> zuluMinutes;

    /** Dry operating weight: the empty weight of the aircraft plus the crew */
    std::optional<double> dow;
    std::optional<int> pax;
    /** Weight of the passengers (84 kg each, standard weight including hand baggage) */
    std::optional<double> paxWeight;
    /** Weight in the holds */
    std::optional<double> cargo;
    /** Passengers, baggage and cargo */
    std::optional<double> trafficLoad;
    std::optional<double> zfw;
    std::optional<double> maxZfw;
    /** Fuel on board when the sheet was made */
    std::optional<double> fuel;
    std::optional<double> tow;
    std::optional<double> maxTow;
    /**
     * The simulator does not know the flight plan: the trip fuel, and so the landing weight, come from the latest
     * SimBrief OFP of the pilot (see applyFlightPlan); without it they stay empty
     */
    std::optional<double> tripFuel;
    std::optional<double> law;
    std::optional<double> maxLaw;
    /** The smallest margin to the maximum weights known */
    std::optional<double> underload;
    /** Which limit gives the underload: "ZFW", "TOW" or "LAW" */
    std::string limitingWeight;
    /** CG at takeoff weight, in percent MAC (the simulator gives the current CG only; ZFW CG is not known) */
    std::optional<double> macTow;
    std::optional<double> macZfw;
    /** Approximate stabilizer trim for takeoff, in units */
    std::optional<double> stabTrim;
    std::vector<LoadSheetZone> paxZones;
    std::vector<LoadSheetZone> cargoZones;
    /**
     * Labels of the values that come from the SimBrief OFP (see applyFlightPlan): "DOW", "PAX", "CARGO", "ZFW", "FUEL",
     * "TOW", "TRIP", "LAW", "MZFW", "MTOW", "MLW". Every other value is the aircraft's (or computed from them): the
     * CG (both MACs) and the trim always are, SimBrief does not give them.
     */
    std::vector<std::string> fromPlan;
};

}  // namespace vc::domain
