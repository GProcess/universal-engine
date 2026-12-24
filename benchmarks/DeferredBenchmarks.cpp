#include "DeferredBenchmarkOperations.hpp"

#if defined(UE_DEFERRED_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#else
#include <algorithm>
#include <array>
#include <chrono>
#include <ratio>
#endif

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename Operation> void Measure(std::string_view name, Operation operation)
    {
        Require(operation(), "Warmup failed");
#if defined(UE_DEFERRED_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope scope{stats};
            Require(operation(), "Allocation workload failed");
        }

        // The existing tracker is thread-local. Cross-thread creation and
        // destruction are not counted as a balanced allocation pair here.
        Require(stats.Allocations != 0, "Expected calling-thread allocation");
        std::cout << name << " calling_thread_allocations=" << stats.Allocations
                  << " calling_thread_bytes=" << stats.RequestedBytes
                  << " calling_thread_frees=" << stats.Deallocations << '\n';
#else
        using Clock = std::chrono::steady_clock;
        constexpr std::size_t Iterations = 128;
        std::array<double, 7> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();

            for (std::size_t i = 0; i < Iterations; ++i)
            {
                Require(operation(), "Timing workload failed");
            }

            sample = std::chrono::duration<double, std::micro>(Clock::now() - start).count() /
                     static_cast<double>(Iterations);
        }

        std::sort(samples.begin(), samples.end());
        std::cout << name << " median_us=" << samples[3] << '\n';
#endif
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_DEFERRED_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope scope{control};
            void* allocation = ::operator new(32);
            ::operator delete(allocation);
        }

        Require(control.Allocations == 1 && control.RequestedBytes == 32 &&
                    control.Deallocations == 1,
                "Allocation instrumentation validation failed");
#endif

        ue::examples::deferred::SFixture fixture;
        Measure("Direct checked deferred worker",
                [&] { return ue::benchmarks::deferred::Direct(fixture); });
        Measure("Extension-selected deferred worker",
                [&] { return ue::benchmarks::deferred::Mediated(fixture); });
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
