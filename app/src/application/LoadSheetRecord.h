#pragma once

#include <string>

#include "domain/CrewTypes.h"
#include "domain/LoadSheet.h"

namespace vc::app {

/**
 * The load sheet of the flight as the dispatcher delivered it, and the captain's signature. The application is the single
 * source of truth: the window in the simulator, the EFB and the read model all show this record.
 */
struct LoadSheetRecord {
    domain::LoadSheet sheet;
    bool signedByCaptain = false;
    /** Name the captain wrote, as printed under the signature */
    std::string captain;
    domain::TimeMs signedAtMs = 0;
};

}  // namespace vc::app
