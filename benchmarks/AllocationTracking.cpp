#include "AllocationTracking.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>

#if defined(_MSC_VER) && !defined(__clang__)
#include <sal.h>
#define UE_USE_CRT_ANNOTATIONS _Use_decl_annotations_
#else
#define UE_USE_CRT_ANNOTATIONS
#endif

namespace
{
    thread_local ue::benchmarks::SAllocationStats* ActiveStats = nullptr;

    [[nodiscard]] void* Allocate(std::size_t size)
    {
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        if (ActiveStats != nullptr)
        {
            ++ActiveStats->Attempts;

            if (ActiveStats->FailOnAttempt == ActiveStats->Attempts ||
                (ActiveStats->FailOnBytes != 0 && ActiveStats->FailOnBytes == size))
            {
                ++ActiveStats->InjectedFailures;
                throw std::bad_alloc{};
            }
        }
#endif
        const auto requested = size;

        if (size == 0)
        {
            size = 1;
        }

        for (;;)
        {
            if (void* memory = std::malloc(size))
            {
                if (ActiveStats != nullptr)
                {
                    ++ActiveStats->Allocations;
                    ActiveStats->RequestedBytes += requested;
                }

                return memory;
            }

            const auto handler = std::get_new_handler();

            if (handler == nullptr)
            {
                throw std::bad_alloc{};
            }

            handler();
        }
    }

    void Deallocate(void* memory) noexcept
    {
        if (memory != nullptr && ActiveStats != nullptr)
        {
            ++ActiveStats->Deallocations;
        }

        std::free(memory);
    }
} // namespace

namespace ue::benchmarks
{
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
    void RecordInvocationEntry(unsigned int& calls) noexcept
    {
        ++calls;
    }
#endif
    AllocationScope::AllocationScope(SAllocationStats& stats) noexcept : Previous_(ActiveStats)
    {
        ActiveStats = &stats;
    }

    AllocationScope::~AllocationScope() noexcept
    {
        ActiveStats = Previous_;
    }
} // namespace ue::benchmarks

// Inherit the CRT contracts for both throwing allocation functions.
UE_USE_CRT_ANNOTATIONS void* operator new(std::size_t size)
{
    return Allocate(size);
}

UE_USE_CRT_ANNOTATIONS void* operator new[](std::size_t size)
{
    return Allocate(size);
}

#undef UE_USE_CRT_ANNOTATIONS

void operator delete(void* memory) noexcept
{
    Deallocate(memory);
}

void operator delete[](void* memory) noexcept
{
    Deallocate(memory);
}

void operator delete(void* memory, std::size_t) noexcept
{
    Deallocate(memory);
}

void operator delete[](void* memory, std::size_t) noexcept
{
    Deallocate(memory);
}
