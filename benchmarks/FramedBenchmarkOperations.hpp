#pragma once

#include "../examples/sdk-consumer/FramedFixture.hpp"

namespace ue::benchmarks::framed
{
    [[nodiscard]] bool Direct(examples::framed::SFixture& fixture);
    [[nodiscard]] bool Mediated(examples::framed::SFixture& fixture);
} // namespace ue::benchmarks::framed
