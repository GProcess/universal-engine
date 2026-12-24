#pragma once

#include "../examples/sdk-consumer/RecursiveFixture.hpp"

namespace ue::benchmarks::recursive
{
    [[nodiscard]] bool Direct(const examples::recursive::SFixture& fixture);
    [[nodiscard]] bool Composed(const examples::recursive::SFixture& fixture);
} // namespace ue::benchmarks::recursive
