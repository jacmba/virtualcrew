#include "LoadSheetBuilder.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "B38mVariables.h"

namespace vc::b38m {

using domain::LoadSheet;
using domain::LoadSheetZone;

namespace {

/** A MTOW of the simulator below this is not a weight of the 737-8 */
constexpr double MIN_PLAUSIBLE_MTOW = 50000.0;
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

double approximateStabTrim(double macPercent) {
    const double units = 8.7 - 0.185 * macPercent;
    return std::clamp(std::round(units * 4.0) / 4.0, 0.25, 8.5);
}

LoadSheet buildLoadSheet(const domain::VariableReader& aircraft) {
    LoadSheet sheet;
    sheet.aircraftType = "B737-8";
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
                    {*name, weight, static_cast<int>(std::lround(weight / limits::PassengerWeight))});
                break;
            case StationKind::Unknown: break;
        }
    }
    if (!stationsKnown) {
        sheet.paxZones.clear();
        sheet.cargoZones.clear();
    } else {
        sheet.pax = static_cast<int>(std::lround(paxKg / limits::PassengerWeight));
        sheet.paxWeight = *sheet.pax * limits::PassengerWeight;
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

    sheet.maxZfw = limits::MaxZeroFuelWeight;
    sheet.maxLaw = limits::MaxLandingWeight;
    const auto simulatorMtow = positive(aircraft.read(var::MaxGrossWeight));
    sheet.maxTow = simulatorMtow && *simulatorMtow >= MIN_PLAUSIBLE_MTOW ? *simulatorMtow : limits::MaxTakeoffWeight;

    // the smallest margin of the weights that are known
    const auto consider = [&sheet](const char* label, const std::optional<double>& weight, double limit) {
        if (!weight) {
            return;
        }
        const double margin = limit - *weight;
        if (!sheet.underload || margin < *sheet.underload) {
            sheet.underload = margin;
            sheet.limitingWeight = label;
        }
    };
    consider("ZFW", sheet.zfw, *sheet.maxZfw);
    consider("TOW", sheet.tow, *sheet.maxTow);
    consider("LAW", sheet.law, *sheet.maxLaw);

    const double cg = aircraft.read(var::CgPercent);
    if (!std::isnan(cg) && cg > 0.0 && cg < MAX_MAC_PERCENT) {
        sheet.macTow = cg;
        sheet.stabTrim = approximateStabTrim(cg);
    }
    return sheet;
}

}  // namespace vc::b38m
