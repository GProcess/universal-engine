#pragma once

#include "../examples/sdk-consumer/ControlFixture.hpp"

namespace ue::benchmarks::control
{
    [[nodiscard]] bool Direct(const examples::control::SFixture& fixture);
    [[nodiscard]] bool Composed(const examples::control::SFixture& fixture);
} // namespace ue::benchmarks::control
