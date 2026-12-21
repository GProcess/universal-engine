#include "CancellationTemporalBenchmarkOperations.hpp"

#if defined(UE_CANCELLATION_TEMPORAL_ALLOCATION_BENCHMARK)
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
#include <vector>

namespace
{
    namespace bench = ue::benchmarks;
    using bench::ETemporalPhase;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    constexpr std::size_t Iterations = 4096;

    template <typename T, typename TPrepare>
    void Prepare(std::vector<T>& states, ETemporalPhase phase, TPrepare prepare)
    {
        states.clear();
        states.resize(Iterations);
        for (auto& state : states)
        {
            prepare(phase, state);
        }
    }

    template <typename T, typename TPrepare, typename TRun>
    void Measure(std::string_view name, ETemporalPhase phase, TPrepare prepare, TRun run)
    {
        std::vector<T> channels;
        channels.reserve(Iterations);
        const std::uint64_t signature = 1U;
        const auto expected = signature * Iterations;
        const auto batch = [&]()
        {
            std::uint64_t sum = 0;
            for (auto& channel : channels)
            {
                const auto observed = run(phase, channel);
                Require(observed == signature, "Invalid operation result");
                sum += observed;
            }
            return sum;
        };
        Prepare(channels, phase, prepare);
        Require(batch() == expected, "Warm-up checksum mismatch");

        std::cout << "\nBenchmark: " << name << '\n' << "  Iterations: " << Iterations << '\n';
#if defined(UE_CANCELLATION_TEMPORAL_ALLOCATION_BENCHMARK)
        Prepare(channels, phase, prepare);
        bench::SAllocationStats stats{};
        std::uint64_t sum = 0;
        {
            const bench::AllocationScope scope{stats};
            sum = batch();
        }
        Require(sum == expected, "Allocation checksum mismatch");
        // Full path owns its entire state lifetime. Do not prescribe the
        // standard library's allocation count or requested storage.
        if (phase == ETemporalPhase::Full)
        {
            Require(stats.Allocations == stats.Deallocations, "Unbalanced full path allocations");
        }
        std::cout << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n';
#else
        std::array<double, 7> samples{};
        for (auto& sample : samples)
        {
            Prepare(channels, phase, prepare);
            const auto start = std::chrono::steady_clock::now();
            const auto sum = batch();
            const auto end = std::chrono::steady_clock::now();
            Require(sum == expected, "Timing checksum mismatch");
            const std::chrono::duration<double, std::nano> elapsed = end - start;
            Require(elapsed.count() > 0.0, "Invalid duration");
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
                  << "  Median (ns/path): " << samples[3] << '\n'
                  << "  Maximum (ns/path): " << samples.back() << '\n';
#endif
        std::cout << "  Checksum per batch: " << expected << '\n';
    }

    void Pair(std::string_view standard, std::string_view native, ETemporalPhase phase)
    {
        Measure<bench::SStandardTemporal>(standard, phase, bench::PrepareStandardTemporal,
                                          bench::RunStandardTemporal);
        Measure<bench::SNativeTemporal>(native, phase, bench::PrepareNativeTemporal,
                                        bench::RunNativeTemporal);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_CANCELLATION_TEMPORAL_ALLOCATION_BENCHMARK)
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
        std::cout << "Benchmark cases: 22\n";
        Pair("Standard create", "Temporal create", ETemporalPhase::Create);
        Pair("Standard request", "Temporal request", ETemporalPhase::Request);
        Pair("Standard query pending", "Temporal query pending", ETemporalPhase::QueryPending);
        Pair("Standard query requested", "Temporal query requested",
             ETemporalPhase::QueryRequested);
        Pair("Standard deadline construction", "Temporal deadline construction",
             ETemporalPhase::DeadlineConstruction);
        Pair("Standard expiration", "Temporal expiration", ETemporalPhase::Expiration);
        Pair("Standard wait until expired pending", "Temporal wait until expired pending",
             ETemporalPhase::WaitUntilPending);
        Pair("Standard wait until expired ready", "Temporal wait until expired ready",
             ETemporalPhase::WaitUntilReady);
        Pair("Standard wait for zero pending", "Temporal wait for zero pending",
             ETemporalPhase::WaitForPending);
        Pair("Standard wait for zero ready", "Temporal wait for zero ready",
             ETemporalPhase::WaitForReady);
        Pair("Standard full stop-state lifetime", "Temporal full stop-state lifetime",
             ETemporalPhase::Full);
        std::cout << "\nCancellation and temporal benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Cancellation and temporal benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
