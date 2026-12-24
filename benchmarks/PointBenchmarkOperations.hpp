#pragma once

#include "../examples/sdk-consumer/PointFixture.hpp"

namespace ue::benchmarks::points
{
    [[nodiscard]] bool Direct(const examples::points::SPrepared& fixture);
    [[nodiscard]] bool Mediated(examples::points::SPrepared& fixture,
                                const extension::PointBinding& binding);
} // namespace ue::benchmarks::points
