#pragma once

#include <memory>

#include "application/crew/CabinFacts.h"
#include "application/ports/CabinPanelPort.h"

namespace vc::a32x {

/**
 * The facts of the Fenix A320 family for the shared flight attendant. With a cabin panel (the FAP of the Fenix through its
 * gateway) the cabin secure reports of our flight attendant also press CABIN READY on the panel: set for the takeoff and the
 * landing, released once the takeoff or the landing is over (the cabin crew reports again for the next one).
 */
class A32xCabinFacts final : public app::crew::CabinFacts {
public:
    explicit A32xCabinFacts(std::shared_ptr<app::CabinPanelPort> panel = nullptr) : panel_(std::move(panel)) {}

    [[nodiscard]] app::crew::CabinSnapshot read(const domain::SopContext& context) const override;
    void onCabinEvent(app::crew::CabinEvent event) const override;

private:
    std::shared_ptr<app::CabinPanelPort> panel_;
};

}  // namespace vc::a32x
