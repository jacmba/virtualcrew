#pragma once

#include "application/crew/CabinFacts.h"

namespace vc::a32x {

/** The facts of the Fenix A320 family for the shared flight attendant */
class A32xCabinFacts final : public app::crew::CabinFacts {
public:
    [[nodiscard]] app::crew::CabinSnapshot read(const domain::SopContext& context) const override;
};

}  // namespace vc::a32x
