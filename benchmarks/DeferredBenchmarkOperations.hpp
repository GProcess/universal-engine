#pragma once

#include "../examples/sdk-consumer/DeferredFixture.hpp"

namespace ue::benchmarks::deferred
{
    [[nodiscard]] bool Direct(examples::deferred::SFixture& fixture);
    [[nodiscard]] bool Mediated(examples::deferred::SFixture& fixture);
} // namespace ue::benchmarks::deferred
