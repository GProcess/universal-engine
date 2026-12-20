#include "ExecutionLifecycleBenchmarkOperations.hpp"

#if defined(UE_EXECUTION_LIFECYCLE_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <ue/execution/ExecutionLifecycle.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
    namespace benchmarks = ue::benchmarks;
    using EOperation = benchmarks::ELifecycleOperation;

    constexpr std::array Immediate{EOperation::Accept, EOperation::Start, EOperation::Terminate};
    constexpr std::array Deferred{EOperation::Accept, EOperation::MarkPending, EOperation::Start,
                                  EOperation::Terminate};
    constexpr std::array Refusals{
        EOperation::Start,  EOperation::Accept,    EOperation::Accept, EOperation::MarkPending,
        EOperation::Reject, EOperation::Terminate, EOperation::Start,  EOperation::Terminate};
    constexpr std::array Rejected{EOperation::Reject, EOperation::Accept, EOperation::Start};

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

#if defined(UE_EXECUTION_LIFECYCLE_ALLOCATION_BENCHMARK)
    void ValidateInstrumentation()
    {
        benchmarks::SAllocationStats stats{};

        {
            const benchmarks::AllocationScope scope{stats};

            void* first = ::operator new(32);
            void* second = ::operator new[](64);

            ::operator delete[](second);
            ::operator delete(first);
        }

        Require(stats.Allocations == 2 && stats.RequestedBytes == 96 && stats.Deallocations == 2,
                "Allocation instrumentation validation failed");

        std::cout << "Allocation instrumentation: OK\n";
    }
#endif

    void Measure(std::string_view name, benchmarks::TLifecycleSequence operations,
                 std::uint64_t signature, benchmarks::TRunLifecycle run)
    {
#if defined(UE_EXECUTION_LIFECYCLE_ALLOCATION_BENCHMARK)
        constexpr std::size_t Iterations = 1'000;
#else
        constexpr std::size_t Iterations = 1'048'576;
#endif

        const auto expected = signature * Iterations;

        const auto runBatch = [&]()
        {
            std::uint64_t checksum = 0;

            for (std::size_t i = 0; i < Iterations; ++i)
            {
                const auto observed = run(operations);

                if (observed != signature)
                {
                    return std::uint64_t{0};
                }

                checksum += observed;
            }

            return checksum;
        };

        Require(runBatch() == expected, "Unexpected warm-up checksum");

        std::cout << "\nBenchmark: " << name << '\n'
                  << "  Iterations: " << Iterations << '\n'
                  << "  Operations per path: " << operations.size() << '\n';

#if defined(UE_EXECUTION_LIFECYCLE_ALLOCATION_BENCHMARK)
        benchmarks::SAllocationStats stats{};
        std::uint64_t checksum = 0;

        {
            const benchmarks::AllocationScope scope{stats};
            checksum = runBatch();
        }

        Require(checksum == expected, "Unexpected allocation checksum");
        Require(stats.Allocations == 0 && stats.RequestedBytes == 0 && stats.Deallocations == 0,
                "Unexpected lifecycle allocation");

        std::cout << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n';
#else
        using Clock = std::chrono::steady_clock;
        constexpr std::size_t SampleCount = 7;

        std::array<double, SampleCount> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();
            const auto checksum = runBatch();
            const auto end = Clock::now();

            Require(checksum == expected, "Unexpected timing checksum");

            const std::chrono::duration<double, std::nano> elapsed = end - start;

            Require(elapsed.count() > 0.0, "Invalid measurement duration");

            sample = elapsed.count() / static_cast<double>(Iterations);
        }

        std::cout << "  Samples (ns/path):";

        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }

        std::cout << '\n';

        std::sort(samples.begin(), samples.end());

        std::cout << "  Minimum (ns/path): " << samples.front() << '\n'
                  << "  Median (ns/path): " << samples[SampleCount / 2] << '\n'
                  << "  Maximum (ns/path): " << samples.back() << '\n';
#endif

        std::cout << "  Checksum per batch: " << expected << '\n';
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_EXECUTION_LIFECYCLE_ALLOCATION_BENCHMARK)
        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3);
#endif

        std::cout << "Benchmark cases: 8\n"
                  << "ExecutionLifecycle: size=" << sizeof(ue::execution::ExecutionLifecycle)
                  << ", alignment=" << alignof(ue::execution::ExecutionLifecycle) << " bytes\n";

        Measure("Native immediate", Immediate, 9787, benchmarks::RunNativeLifecycle);
        Measure("Tracked immediate", Immediate, 9787, benchmarks::RunTrackedLifecycle);

        Measure("Native deferred", Deferred, 308795, benchmarks::RunNativeLifecycle);
        Measure("Tracked deferred", Deferred, 308795, benchmarks::RunTrackedLifecycle);

        Measure("Native mixed refusals", Refusals, 147385118554ULL, benchmarks::RunNativeLifecycle);
        Measure("Tracked mixed refusals", Refusals, 147385118554ULL,
                benchmarks::RunTrackedLifecycle);

        Measure("Native rejected", Rejected, 24278, benchmarks::RunNativeLifecycle);
        Measure("Tracked rejected", Rejected, 24278, benchmarks::RunTrackedLifecycle);

        std::cout << "\nExecution lifecycle benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Execution lifecycle benchmark failure: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
