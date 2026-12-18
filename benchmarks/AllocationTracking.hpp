#pragma once

#include <cstdint>

namespace ue::benchmarks
{
    struct SAllocationStats
    {
        std::uint64_t Allocations = 0;
        std::uint64_t RequestedBytes = 0;
        std::uint64_t Deallocations = 0;
    };

    class AllocationScope final
    {
    public:
        explicit AllocationScope(SAllocationStats& stats) noexcept;

        AllocationScope(const AllocationScope&) = delete;
        AllocationScope& operator=(const AllocationScope&) = delete;

        ~AllocationScope() noexcept;

    private:
        SAllocationStats* Previous_;
    };
} // namespace ue::benchmarks
