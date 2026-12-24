#pragma once

#include "../examples/sdk-consumer/SequenceFixture.hpp"

namespace ue::benchmarks::sequence
{
    [[nodiscard]] bool Direct(const examples::sequence::SArithmeticFixture& fixture);
    [[nodiscard]] bool Composed(const examples::sequence::SArithmeticFixture& fixture);
} // namespace ue::benchmarks::sequence
