#include "ConcurrentExecutionBenchmarkOperations.hpp"

#if defined(UE_CONCURRENT_EXECUTION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
    namespace bench = ue::benchmarks;
    using bench::EConcurrentPhase;

    constexpr std::size_t StateCount = 32;
    using States = std::array<bench::SConcurrentState, StateCount>;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool IsWait(EConcurrentPhase phase)
    {
        return phase == EConcurrentPhase::Ready || phase == EConcurrentPhase::Canceled ||
               phase == EConcurrentPhase::Expired;
    }

    template <typename TPrepare, typename TRun>
    void Measure(std::string_view name, EConcurrentPhase phase, bool native, TPrepare prepare,
                 TRun run)
    {
        const std::size_t repetitions = IsWait(phase) ? 128U : 1U;
        const auto expected = static_cast<std::uint64_t>(StateCount * repetitions);
        const auto prepareBatch = [&](States& states)
        {
            for (auto& state : states)
            {
                prepare(phase, state);
            }
        };
        const auto batch = [&](States& states)
        {
            std::uint64_t sum = 0;
            for (auto& state : states)
            {
                for (std::size_t i = 0; i < repetitions; ++i)
                {
                    const auto observed = run(phase, state);
                    Require(observed == 1U, "Invalid concurrent operation result");
                    sum += observed;
                }
            }
            return sum;
        };
        {
            States warmup{};
            prepareBatch(warmup);
            Require(batch(warmup) == expected, "Warm-up checksum mismatch");
        }
        std::cout << "\nBenchmark: " << name << '\n' << "  Iterations: " << expected << '\n';
#if defined(UE_CONCURRENT_EXECUTION_ALLOCATION_BENCHMARK)
        States states{};
        prepareBatch(states);
        bench::SAllocationStats stats{};
        std::uint64_t sum = 0;
        {
            const bench::AllocationScope scope{stats};
            sum = batch(states);
        }
        Require(sum == expected, "Allocation checksum mismatch");
        // Tracking is thread-local: do not infer cross-thread balance or
        // OS thread resource consumption from these observations.
        if (native && IsWait(phase))
        {
            Require(stats.Allocations == 0, "Immediate native wait allocated on calling thread");
        }
        std::cout << "  Allocations (calling thread): " << stats.Allocations << '\n'
                  << "  Requested bytes (calling thread): " << stats.RequestedBytes << '\n'
                  << "  Deallocations (calling thread): " << stats.Deallocations << '\n';
#else
        static_cast<void>(native);
        std::array<double, 7> samples{};
        for (auto& sample : samples)
        {
            States states{};
            prepareBatch(states);
            const auto start = std::chrono::steady_clock::now();
            const auto sum = batch(states);
            const auto end = std::chrono::steady_clock::now();
            Require(sum == expected, "Timing checksum mismatch");
            const std::chrono::duration<double, std::nano> elapsed = end - start;
            Require(elapsed.count() > 0.0, "Invalid duration");
            sample = elapsed.count() / static_cast<double>(expected);
        }
        std::cout << "  Samples (ns/path):";
        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }
        std::cout << '\n';
        std::sort(samples.begin(), samples.end());
        std::cout << "  Minimum (ns/path): " << samples.front() << '\n'
                  << "  Median (ns/path): " << samples[3] << '\n'
                  << "  Maximum (ns/path): " << samples.back() << '\n';
#endif
        std::cout << "  Checksum per batch: " << expected << '\n';
    }

    void Pair(std::string_view standard, std::string_view native, EConcurrentPhase phase)
    {
        Measure(standard, phase, false, bench::PrepareStandardConcurrent,
                bench::RunStandardConcurrent);
        Measure(native, phase, true, bench::PrepareNativeConcurrent, bench::RunNativeConcurrent);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_CONCURRENT_EXECUTION_ALLOCATION_BENCHMARK)
        bench::SAllocationStats control{};
        {
            const bench::AllocationScope scope{control};
            void* first = ::operator new(32);
            void* second = ::operator new[](64);
            ::operator delete[](second);
            ::operator delete(first);
        }
        Require(control.Allocations == 2 && control.RequestedBytes == 96 &&
                    control.Deallocations == 2,
                "Allocation instrumentation validation failed");
        std::cout << "Allocation instrumentation: OK\n";
#else
        std::cout << std::fixed << std::setprecision(3);
#endif
        std::cout << "Standard worker size/alignment: " << sizeof(std::jthread) << '/'
                  << alignof(std::jthread) << '\n'
                  << "Native worker size/alignment: " << sizeof(ue::execution::ExecutionWorker)
                  << '/' << alignof(ue::execution::ExecutionWorker) << '\n'
                  << "Benchmark cases: 14\n";
        Pair("Standard start", "Worker start", EConcurrentPhase::Start);
        Pair("Standard join", "Worker join", EConcurrentPhase::Join);
        Pair("Standard stop request", "Worker stop request", EConcurrentPhase::Request);
        Pair("Standard lifetime", "Worker lifetime", EConcurrentPhase::Lifetime);
        Pair("Standard ready wait", "Condition ready wait", EConcurrentPhase::Ready);
        Pair("Standard canceled wait", "Condition canceled wait", EConcurrentPhase::Canceled);
        Pair("Standard expired wait", "Condition expired wait", EConcurrentPhase::Expired);
        std::cout << "\nConcurrent execution benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Concurrent execution benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
