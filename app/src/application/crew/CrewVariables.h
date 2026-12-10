#pragma once

#include <array>
#include <string_view>
#include <vector>

#include "application/ports/SimulatorPort.h"

namespace vc::app::crew {

/** Standard simulation variables of the crew facts that every aircraft module subscribes to (see loadSheetVariables) */
namespace var {

/*
 * The load sheet (see LoadSheetBuilder.h): weights in kilograms, the CG in percent MAC, the date and time (zulu) of the
 * simulation, the payload stations by index (1-based) and the text variables of the flight.
 */
inline constexpr std::string_view TotalWeight = "A:TOTAL WEIGHT";
/** Total fuel on board, in kilograms */
inline constexpr std::string_view FuelQuantity = "A:FUEL TOTAL QUANTITY WEIGHT";
inline constexpr std::string_view EmptyWeight = "A:EMPTY WEIGHT";
inline constexpr std::string_view MaxGrossWeight = "A:MAX GROSS WEIGHT";
/** Longitudinal CG in percent of the mean aerodynamic chord (unit "percent": 0 to 100) */
inline constexpr std::string_view CgPercent = "A:CG PERCENT";
inline constexpr std::string_view PayloadStationCount = "A:PAYLOAD STATION COUNT";
inline constexpr std::string_view ZuluYear = "A:ZULU YEAR";
inline constexpr std::string_view ZuluMonth = "A:ZULU MONTH OF YEAR";
inline constexpr std::string_view ZuluDay = "A:ZULU DAY OF MONTH";
/** Seconds since midnight, zulu */
inline constexpr std::string_view ZuluTime = "A:ZULU TIME";
inline constexpr std::string_view AtcId = "A:ATC ID";
inline constexpr std::string_view AtcAirline = "A:ATC AIRLINE";
inline constexpr std::string_view AtcFlightNumber = "A:ATC FLIGHT NUMBER";
/** Payload stations read (the simulator has no limit documented; the Asobo 737 uses fewer) */
inline constexpr int PAYLOAD_STATIONS = 20;
inline constexpr std::array<std::string_view, PAYLOAD_STATIONS> PayloadStationWeight = {
    "A:PAYLOAD STATION WEIGHT:1",
    "A:PAYLOAD STATION WEIGHT:2",
    "A:PAYLOAD STATION WEIGHT:3",
    "A:PAYLOAD STATION WEIGHT:4",
    "A:PAYLOAD STATION WEIGHT:5",
    "A:PAYLOAD STATION WEIGHT:6",
    "A:PAYLOAD STATION WEIGHT:7",
    "A:PAYLOAD STATION WEIGHT:8",
    "A:PAYLOAD STATION WEIGHT:9",
    "A:PAYLOAD STATION WEIGHT:10",
    "A:PAYLOAD STATION WEIGHT:11",
    "A:PAYLOAD STATION WEIGHT:12",
    "A:PAYLOAD STATION WEIGHT:13",
    "A:PAYLOAD STATION WEIGHT:14",
    "A:PAYLOAD STATION WEIGHT:15",
    "A:PAYLOAD STATION WEIGHT:16",
    "A:PAYLOAD STATION WEIGHT:17",
    "A:PAYLOAD STATION WEIGHT:18",
    "A:PAYLOAD STATION WEIGHT:19",
    "A:PAYLOAD STATION WEIGHT:20",
};
inline constexpr std::array<std::string_view, PAYLOAD_STATIONS> PayloadStationName = {
    "A:PAYLOAD STATION NAME:1",
    "A:PAYLOAD STATION NAME:2",
    "A:PAYLOAD STATION NAME:3",
    "A:PAYLOAD STATION NAME:4",
    "A:PAYLOAD STATION NAME:5",
    "A:PAYLOAD STATION NAME:6",
    "A:PAYLOAD STATION NAME:7",
    "A:PAYLOAD STATION NAME:8",
    "A:PAYLOAD STATION NAME:9",
    "A:PAYLOAD STATION NAME:10",
    "A:PAYLOAD STATION NAME:11",
    "A:PAYLOAD STATION NAME:12",
    "A:PAYLOAD STATION NAME:13",
    "A:PAYLOAD STATION NAME:14",
    "A:PAYLOAD STATION NAME:15",
    "A:PAYLOAD STATION NAME:16",
    "A:PAYLOAD STATION NAME:17",
    "A:PAYLOAD STATION NAME:18",
    "A:PAYLOAD STATION NAME:19",
    "A:PAYLOAD STATION NAME:20",
};

}  // namespace var

/**
 * The variables the shared crew (dispatcher, load sheet) reads, in the order of the subscription: weights, CG, date and
 * time, payload stations and the text variables of the flight. They are standard simulation variables: every aircraft
 * module appends this list to its own.
 */
std::vector<VariableSpec> loadSheetVariables();

}  // namespace vc::app::crew
