#pragma once

#include "../examples/sdk-consumer/RestrictiveFixture.hpp"

namespace ue::benchmarks::restrictive
{
    [[nodiscard]] bool Direct(examples::restrictive::SFixture& fixture);
    [[nodiscard]] bool Mediated(examples::restrictive::SFixture& fixture);
} // namespace ue::benchmarks::restrictive
