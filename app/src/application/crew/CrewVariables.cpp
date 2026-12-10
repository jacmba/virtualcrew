#include "CrewVariables.h"

namespace vc::app::crew {

namespace {

VariableSpec spec(std::string_view name, const char* unit) {
    return {std::string(name), unit};
}

}  // namespace

std::vector<VariableSpec> loadSheetVariables() {
    std::vector<VariableSpec> list;
    list.push_back(spec(var::TotalWeight, "kilograms"));
    list.push_back(spec(var::FuelQuantity, "kilograms"));
    list.push_back(spec(var::EmptyWeight, "kilograms"));
    list.push_back(spec(var::MaxGrossWeight, "kilograms"));
    list.push_back(spec(var::CgPercent, "percent"));
    list.push_back(spec(var::PayloadStationCount, "number"));
    list.push_back(spec(var::ZuluYear, "number"));
    list.push_back(spec(var::ZuluMonth, "number"));
    list.push_back(spec(var::ZuluDay, "number"));
    list.push_back(spec(var::ZuluTime, "seconds"));
    for (int i = 0; i < var::PAYLOAD_STATIONS; ++i) {
        list.push_back(spec(var::PayloadStationWeight[static_cast<std::size_t>(i)], "kilograms"));
        list.push_back(spec(var::PayloadStationName[static_cast<std::size_t>(i)], TEXT_UNIT));
    }
    list.push_back(spec(var::AtcId, TEXT_UNIT));
    list.push_back(spec(var::AtcAirline, TEXT_UNIT));
    list.push_back(spec(var::AtcFlightNumber, TEXT_UNIT));
    return list;
}

}  // namespace vc::app::crew
