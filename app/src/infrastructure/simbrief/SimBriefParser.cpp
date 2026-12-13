#include "SimBriefParser.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <cmath>

namespace vc::infra {

namespace {

constexpr double KG_PER_LB = 0.45359237;

std::optional<double> number(const QJsonObject& object, const char* key) {
    const QJsonValue value = object.value(QLatin1String(key));
    double result = 0.0;
    if (value.isDouble()) {
        result = value.toDouble();
    } else if (value.isString()) {
        bool ok = false;
        result = value.toString().trimmed().toDouble(&ok);
        if (!ok) {
            return std::nullopt;
        }
    } else {
        return std::nullopt;
    }
    return std::isfinite(result) ? std::optional<double>(result) : std::nullopt;
}

std::string text(const QJsonObject& object, const char* key) {
    const QJsonValue value = object.value(QLatin1String(key));
    if (value.isString()) {
        return value.toString().trimmed().toStdString();
    }
    if (value.isDouble()) {
        return QString::number(static_cast<long long>(value.toDouble())).toStdString();
    }
    return {};
}

std::optional<double> positive(std::optional<double> value) {
    return value && *value > 0.0 ? value : std::nullopt;
}

}  // namespace

app::FlightPlanResult parseSimBriefOfp(const QByteArray& json) {
    app::FlightPlanResult result;
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(json, &parseError);
    if (!document.isObject()) {
        result.error = "the answer is not JSON";
        return result;
    }
    const QJsonObject root = document.object();
    const QJsonObject fetch = root.value("fetch").toObject();
    const QString status = fetch.value("status").toString();
    if (!status.isEmpty() && status.compare("Success", Qt::CaseInsensitive) != 0) {
        // e.g. "Error: Unknown UserID"
        result.error = "SimBrief says: " + status.left(80).toStdString();
        return result;
    }
    const QJsonObject general = root.value("general").toObject();
    const QJsonObject params = root.value("params").toObject();
    const QJsonObject fuelObject = root.value("fuel").toObject();
    const QJsonObject weights = root.value("weights").toObject();
    if (general.isEmpty() && fuelObject.isEmpty() && weights.isEmpty()) {
        result.error = "the answer has no flight plan";
        return result;
    }

    const QString units = params.value("units").toString().trimmed().toLower();
    const double factor = units == "lbs" || units == "lb" ? KG_PER_LB : 1.0;
    const auto kg = [factor](std::optional<double> value) {
        return value ? std::optional<double>(*value * factor) : std::nullopt;
    };

    domain::FlightPlan plan;
    plan.airlineIcao = text(general, "icao_airline");
    plan.flightNumber = text(general, "flight_number");
    plan.origin = text(root.value("origin").toObject(), "icao_code");
    plan.destination = text(root.value("destination").toObject(), "icao_code");
    const QJsonObject aircraft = root.value("aircraft").toObject();
    plan.aircraftIcao = text(aircraft, "icaocode");
    plan.registration = text(aircraft, "reg");

    // trip fuel: the estimated burn; older/other outputs give the enroute burn, or takeoff fuel - landing fuel
    auto trip = positive(number(fuelObject, "est_burn"));
    if (!trip) {
        trip = positive(number(fuelObject, "enroute_burn"));
    }
    if (!trip) {
        const auto takeoff = number(fuelObject, "plan_takeoff");
        const auto landing = number(fuelObject, "plan_landing");
        if (takeoff && landing) {
            trip = positive(*takeoff - *landing);
        }
    }
    plan.tripFuelKg = kg(trip);
    plan.plannedRampFuelKg = kg(positive(number(fuelObject, "plan_ramp")));
    plan.plannedTakeoffFuelKg = kg(positive(number(fuelObject, "plan_takeoff")));
    plan.estZfwKg = kg(positive(number(weights, "est_zfw")));
    plan.estTowKg = kg(positive(number(weights, "est_tow")));
    plan.estLdwKg = kg(positive(number(weights, "est_ldw")));
    plan.maxZfwKg = kg(positive(number(weights, "max_zfw")));
    plan.maxTowKg = kg(positive(number(weights, "max_tow")));
    plan.maxLdwKg = kg(positive(number(weights, "max_ldw")));
    if (const auto pax = number(weights, "pax_count"); pax && *pax >= 0.0) {
        plan.paxCount = static_cast<int>(std::lround(*pax));
    }
    plan.oewKg = kg(positive(number(weights, "oew")));
    plan.paxUnitWeightKg = kg(positive(number(weights, "pax_weight")));
    if (const auto cargo = number(weights, "cargo"); cargo && *cargo >= 0.0) {
        plan.cargoKg = kg(cargo);  // an empty hold is a real answer
    }
    plan.payloadKg = kg(positive(number(weights, "payload")));
    if (const auto generated = positive(number(params, "time_generated"))) {
        plan.generatedUnix = static_cast<long long>(*generated);
    }
    result.plan = std::move(plan);
    return result;
}

}  // namespace vc::infra
