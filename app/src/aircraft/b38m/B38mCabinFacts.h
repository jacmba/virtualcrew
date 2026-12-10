#pragma once

#include "application/crew/CabinFacts.h"

namespace vc::b38m {

/** The facts of the 737 MAX for the shared flight attendant: its variables and the pedestal preflight flow */
class B38mCabinFacts final : public app::crew::CabinFacts {
public:
    [[nodiscard]] app::crew::CabinSnapshot read(const domain::SopContext& context) const override;
};

}  // namespace vc::b38m
