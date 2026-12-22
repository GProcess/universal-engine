#pragma once

#include <cstdint>

namespace ue::benchmarks::isolation_workload
{
    bool ReferenceAdmission(std::uint64_t seed) noexcept;
    bool EngineAdmission(std::uint64_t seed) noexcept;
} // namespace ue::benchmarks::isolation_workload
