#include "CompositionBenchmarkOperations.hpp"

#if defined(UE_COMPOSITION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <array>
#include <chrono>
#include <ratio>
#endif

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
    namespace composition = ue::benchmarks::composition;
    namespace fixture = ue::examples::composition;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename Operation>
    void Measure(std::string_view name, std::size_t count, Operation operation)
    {
        Require(operation(), "Warmup failed");
#if defined(UE_COMPOSITION_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope scope{stats};
            Require(operation(), "Allocation workload failed");
        }

        Require(stats.Allocations == stats.Deallocations, "Unbalanced C++ allocations");
        std::cout << name << " nodes=" << count << " allocations=" << stats.Allocations
                  << " bytes=" << stats.RequestedBytes << " frees=" << stats.Deallocations << '\n';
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
        std::cout << name << " nodes=" << count << " median_us=" << samples[3] << '\n';
#endif
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_COMPOSITION_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope scope{control};
            void* allocation = ::operator new(32);
            ::operator delete(allocation);
        }

        Require(control.Allocations == 1 && control.RequestedBytes == 32 &&
                    control.Deallocations == 1,
                "Allocation instrumentation validation failed");
        std::cout << "Allocation instrumentation: OK\n";
#endif

        const auto representation = fixture::MakeRepresentation();
        const fixture::SContract interface{"example.bench_interface", representation};
        const fixture::SContract operation{"example.bench_operation", representation};

        for (const std::size_t count : {1U, 16U, 128U})
        {
            const composition::SChain chain{count, operation.View};
            Measure("Specialized chain reference", count, [&]
                    { return composition::CheckReference(chain, interface.View, operation.View); });
            Measure("Owned validated definition", count,
                    [&] { return composition::CheckDefinition(chain, interface.View); });
        }

        Require(fixture::ValidationCalls == 0, "Structural validation invoked content validator");
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
