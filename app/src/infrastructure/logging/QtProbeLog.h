#pragma once

#include <QFile>

#include "application/ports/ProbePort.h"

namespace vc::infra {

/**
 * The dedicated file of the "Probe aircraft variables" diagnostic: `probe-<date>-<time>.log` next to virtualcrew.log
 * (Documents/VirtualCrew), one time-stamped line per entry.
 */
class QtProbeLog final : public app::ProbeLog {
public:
    ~QtProbeLog() override { close(); }

    std::string open() override;
    void write(const std::string& line) override;
    void close() override;

private:
    QFile file_;
};

}  // namespace vc::infra
