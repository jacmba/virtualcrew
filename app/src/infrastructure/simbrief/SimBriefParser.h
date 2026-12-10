#pragma once

#include <QByteArray>

#include "application/ports/FlightPlanPort.h"

namespace vc::infra {

/**
 * Reads the JSON of the SimBrief OFP (xml.fetcher.php?json=1) into a flight plan, weights and fuel in kilograms
 * (`params.units` "lbs" is converted). Defensive: SimBrief writes numbers as strings, and a field that is missing or
 * not a number is left empty. A response that is not an OFP (error status, no JSON) gives no plan and a short `error`.
 */
app::FlightPlanResult parseSimBriefOfp(const QByteArray& json);

}  // namespace vc::infra
