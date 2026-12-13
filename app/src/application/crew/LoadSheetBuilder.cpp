#include "LoadSheetBuilder.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "CrewVariables.h"

namespace vc::app::crew {

using domain::LoadSheet;
using domain::LoadSheetZone;

namespace {

constexpr double MAX_MAC_PERCENT = 60.0;

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

std::string trimmed(std::string text) {
    const auto notSpace = [](unsigned char c) { return std::isspace(c) == 0; };
    text.erase(text.begin(), std::find_if(text.begin(), text.end(), notSpace));
    text.erase(std::find_if(text.rbegin(), text.rend(), notSpace).base(), text.end());
    return text;
}

bool contains(const std::string& text, std::initializer_list<const char*> words) {
    return std::any_of(words.begin(), words.end(), [&text](const char* word) { return text.find(word) != std::string::npos; });
}

std::optional<double> positive(double value) {
    return !std::isnan(value) && value > 0.0 ? std::optional<double>(value) : std::nullopt;
}

std::optional<double> nonNegative(double value) {
    return !std::isnan(value) && value >= 0.0 ? std::optional<double>(value) : std::nullopt;
}

std::optional<std::string> text(const domain::VariableReader& reader, std::string_view name) {
    const auto value = reader.text(name);
    if (!value) {
        return std::nullopt;
    }
    auto clean = trimmed(*value);
    return clean.empty() ? std::nullopt : std::optional<std::string>(std::move(clean));
}

std::optional<std::string> planText(const std::string& value) {
    auto clean = trimmed(value);
    return clean.empty() ? std::nullopt : std::optional<std::string>(std::move(clean));
}

/** The smallest margin of the weights that are known, and which weight gives it */
void computeUnderload(LoadSheet& sheet) {
    sheet.underload.reset();
    sheet.limitingWeight.clear();
    const auto consider = [&sheet](const char* label, const std::optional<double>& weight, const std::optional<double>& limit) {
        if (!weight || !limit) {
            return;
        }
        const double margin = *limit - *weight;
        if (!sheet.underload || margin < *sheet.underload) {
            sheet.underload = margin;
            sheet.limitingWeight = label;
        }
    };
    consider("ZFW", sheet.zfw, sheet.maxZfw);
    consider("TOW", sheet.tow, sheet.maxTow);
    // the landing weight is known only with a flight plan; a limit of 0 is "no limit known"
    if (sheet.maxLaw && *sheet.maxLaw > 0.0) {
        consider("LAW", sheet.law, sheet.maxLaw);
    }
}

}  // namespace

StationKind classifyStation(const std::string& name) {
    const std::string n = upper(trimmed(name));
    if (n.empty()) {
        return StationKind::Unknown;
    }
    if (contains(n, {"CARGO", "BAGGAGE", "BAG", "HOLD", "FREIGHT", "LUGGAGE", "BULK"})) {
        return StationKind::Cargo;
    }
    if (contains(n, {"PILOT", "CAPTAIN", "FIRST OFFICER", "CREW", "FLIGHT DECK", "COCKPIT"})) {
        return StationKind::Crew;
    }
    return StationKind::Passengers;
}

LoadSheet buildLoadSheet(const domain::VariableReader& aircraft, const LoadSheetProfile& profile,
                         const domain::FlightPlan* plan) {
    LoadSheet sheet;
    sheet.aircraftType = profile.aircraftType;
    sheet.registration = text(aircraft, var::AtcId);
    sheet.airline = text(aircraft, var::AtcAirline);
    sheet.flightNumber = text(aircraft, var::AtcFlightNumber);

    const double year = aircraft.read(var::ZuluYear);
    const double month = aircraft.read(var::ZuluMonth);
    const double day = aircraft.read(var::ZuluDay);
    if (!std::isnan(year) && !std::isnan(month) && !std::isnan(day) && year > 1900 && month >= 1 && month <= 12 &&
        day >= 1 && day <= 31) {
        sheet.year = static_cast<int>(year);
        sheet.month = static_cast<int>(month);
        sheet.day = static_cast<int>(day);
    }
    if (const double seconds = aircraft.read(var::ZuluTime); !std::isnan(seconds) && seconds >= 0.0) {
        sheet.zuluMinutes = static_cast<int>(seconds / 60.0) % (24 * 60);
    }

    const auto total = positive(aircraft.read(var::TotalWeight));
    const auto empty = positive(aircraft.read(var::EmptyWeight));
    const auto fuel = nonNegative(aircraft.read(var::FuelQuantity));

    // payload stations: pilots, passenger sections and holds, if every station has a name
    const double countValue = aircraft.read(var::PayloadStationCount);
    const int count = std::isnan(countValue) ? 0 : std::clamp(static_cast<int>(countValue), 0, var::PAYLOAD_STATIONS);
    bool stationsKnown = count > 0;
    double crewWeight = 0.0;
    double paxKg = 0.0;
    double cargoKg = 0.0;
    for (int i = 0; i < count && stationsKnown; ++i) {
        const double weight = aircraft.read(var::PayloadStationWeight[static_cast<std::size_t>(i)]);
        const auto name = text(aircraft, var::PayloadStationName[static_cast<std::size_t>(i)]);
        const auto kind = name ? classifyStation(*name) : StationKind::Unknown;
        if (std::isnan(weight) || weight < 0.0 || kind == StationKind::Unknown) {
            stationsKnown = false;
            break;
        }
        switch (kind) {
            case StationKind::Crew: crewWeight += weight; break;
            case StationKind::Cargo:
                cargoKg += weight;
                sheet.cargoZones.push_back({*name, weight, 0});
                break;
            case StationKind::Passengers:
                paxKg += weight;
                sheet.paxZones.push_back(
                    {*name, weight, static_cast<int>(std::lround(weight / profile.passengerWeight))});
                break;
            case StationKind::Unknown: break;
        }
    }
    if (!stationsKnown) {
        sheet.paxZones.clear();
        sheet.cargoZones.clear();
    } else {
        sheet.pax = static_cast<int>(std::lround(paxKg / profile.passengerWeight));
        sheet.paxWeight = *sheet.pax * profile.passengerWeight;
        sheet.cargo = cargoKg;
    }

    if (empty) {
        sheet.dow = *empty + (stationsKnown ? crewWeight : 0.0);
    }
    sheet.fuel = fuel;
    if (total && fuel && *total >= *fuel) {
        sheet.zfw = *total - *fuel;
    }
    sheet.tow = total;
    if (sheet.zfw && sheet.dow && *sheet.zfw >= *sheet.dow) {
        sheet.trafficLoad = *sheet.zfw - *sheet.dow;
    }

    sheet.maxZfw = profile.maxZeroFuelWeight;
    sheet.maxLaw = profile.maxLandingWeight;
    const auto simulatorMtow = positive(aircraft.read(var::MaxGrossWeight));
    sheet.maxTow = simulatorMtow && *simulatorMtow >= profile.minPlausibleMtow ? *simulatorMtow : profile.maxTakeoffWeight;

    computeUnderload(sheet);

    const double cg = aircraft.read(var::CgPercent);
    if (!std::isnan(cg) && cg > 0.0 && cg < MAX_MAC_PERCENT) {
        sheet.macTow = cg;
        if (profile.stabTrim != nullptr) {
            sheet.stabTrim = profile.stabTrim(cg);
        }
    }
    if (plan != nullptr) {
        applyFlightPlan(sheet, *plan, profile.passengerWeight);
    }
    return sheet;
}

void applyFlightPlan(LoadSheet& sheet, const domain::FlightPlan& plan, double passengerWeightKg) {
    sheet.fromPlan.clear();
    // the plan first, the simulator's value (what the aircraft says) when the plan has none
    const auto take = [&sheet](const char* label, std::optional<double>& target, const std::optional<double>& value) {
        if (value && *value > 0.0) {
            target = value;
            sheet.fromPlan.emplace_back(label);
        }
    };
    if (const auto value = planText(plan.registration)) {
        sheet.registration = value;
    }
    if (const auto value = planText(plan.airlineIcao)) {
        sheet.airline = value;
    }
    if (const auto value = planText(plan.flightNumber)) {
        sheet.flightNumber = value;
    }
    take("DOW", sheet.dow, plan.oewKg);
    if (plan.paxCount && *plan.paxCount >= 0) {
        sheet.pax = *plan.paxCount;
        const double unit = plan.paxUnitWeightKg ? *plan.paxUnitWeightKg : passengerWeightKg;
        sheet.paxWeight = *plan.paxCount * unit;
        sheet.fromPlan.emplace_back("PAX");
    }
    if (plan.cargoKg && *plan.cargoKg >= 0.0) {
        sheet.cargo = plan.cargoKg;
        sheet.fromPlan.emplace_back("CARGO");
    }
    take("ZFW", sheet.zfw, plan.estZfwKg);
    take("FUEL", sheet.fuel, plan.plannedTakeoffFuelKg);
    take("TOW", sheet.tow, plan.estTowKg);
    take("MZFW", sheet.maxZfw, plan.maxZfwKg);
    take("MTOW", sheet.maxTow, plan.maxTowKg);
    take("MLW", sheet.maxLaw, plan.maxLdwKg);
    take("TRIP", sheet.tripFuel, plan.tripFuelKg);
    if (plan.estLdwKg && *plan.estLdwKg > 0.0) {
        sheet.law = plan.estLdwKg;
        sheet.fromPlan.emplace_back("LAW");
    } else if (plan.tripFuelKg && *plan.tripFuelKg > 0.0 && sheet.tow && *sheet.tow > *plan.tripFuelKg) {
        // the plan gives no landing weight: the takeoff weight of the sheet (the plan's or the aircraft's) - the trip fuel
        sheet.law = *sheet.tow - *plan.tripFuelKg;
        sheet.fromPlan.emplace_back("LAW");
    }
    // the traffic load follows the weights the sheet shows: the plan's payload when it gives one, else ZFW - DOW
    if (plan.payloadKg && *plan.payloadKg > 0.0) {
        sheet.trafficLoad = plan.payloadKg;
    } else if (sheet.zfw && sheet.dow && *sheet.zfw >= *sheet.dow) {
        sheet.trafficLoad = *sheet.zfw - *sheet.dow;
    }
    // the zones are the aircraft's own detail: with the plan's passengers they would not add up to the total
    if (plan.paxCount && sheet.paxWeight && !sheet.paxZones.empty()) {
        sheet.paxZones.clear();
    }
    if (plan.cargoKg && !sheet.cargoZones.empty()) {
        sheet.cargoZones.clear();
    }
    computeUnderload(sheet);
}

}  // namespace vc::app::crew
