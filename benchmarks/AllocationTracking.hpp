#pragma once

#include <cstdint>

namespace ue::benchmarks
{
    struct SAllocationStats
    {
        std::uint64_t Allocations = 0;
        std::uint64_t RequestedBytes = 0;
        std::uint64_t Deallocations = 0;
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        std::uint64_t Attempts = 0;
        std::uint64_t FailOnAttempt = 0;
        std::uint64_t FailOnBytes = 0;
        std::uint64_t InjectedFailures = 0;
#endif
    };

#if defined(UE_ALLOCATION_FAILURE_INJECTION)
    void RecordInvocationEntry(unsigned int& calls) noexcept;
#endif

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
