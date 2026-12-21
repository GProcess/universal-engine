#include "CompletionBenchmarkOperations.hpp"

#if defined(UE_COMPLETION_ALLOCATION_BENCHMARK)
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
    using bench::ECompletionPhase;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    constexpr std::size_t Iterations = 4096;

    template <typename T, typename TMake, typename TRun>
    void Prepare(std::vector<T>& channels, ECompletionPhase phase, TMake make, TRun run)
    {
        channels.clear();
        channels.resize(Iterations);
        if (phase != ECompletionPhase::Create && phase != ECompletionPhase::Full)
        {
            for (auto& channel : channels)
            {
                channel = make();
                if (phase == ECompletionPhase::Ready || phase == ECompletionPhase::Consume)
                {
                    Require(run(ECompletionPhase::Publish, channel) == 1, "Setup failed");
                }
            }
        }
    }

    template <typename T, typename TMake, typename TRun>
    void Measure(std::string_view name, ECompletionPhase phase, TMake make, TRun run)
    {
        std::vector<T> channels;
        channels.reserve(Iterations);
        const std::uint64_t signature =
            phase == ECompletionPhase::Consume || phase == ECompletionPhase::Full ? 42U : 1U;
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
        Prepare(channels, phase, make, run);
        Require(batch() == expected, "Warm-up checksum mismatch");

        std::cout << "\nBenchmark: " << name << '\n' << "  Iterations: " << Iterations << '\n';
#if defined(UE_COMPLETION_ALLOCATION_BENCHMARK)
        Prepare(channels, phase, make, run);
        bench::SAllocationStats stats{};
        std::uint64_t sum = 0;
        {
            const bench::AllocationScope scope{stats};
            sum = batch();
        }
        Require(sum == expected, "Allocation checksum mismatch");
        // Full path owns its entire state lifetime. Do not prescribe the
        // standard library's allocation count or requested storage.
        if (phase == ECompletionPhase::Full)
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
            Prepare(channels, phase, make, run);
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

    void Pair(std::string_view standard, std::string_view native, ECompletionPhase phase)
    {
        Measure<bench::SStandardCompletion>(standard, phase, bench::MakeStandardCompletion,
                                            bench::RunStandardCompletion);
        Measure<bench::TNativeCompletion>(native, phase, bench::MakeNativeCompletion,
                                          bench::RunNativeCompletion);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_COMPLETION_ALLOCATION_BENCHMARK)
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
        std::cout << "Benchmark cases: 12\n";
        Pair("Standard create", "Completion create", ECompletionPhase::Create);
        Pair("Standard publish", "Completion publish", ECompletionPhase::Publish);
        Pair("Standard pending", "Completion pending", ECompletionPhase::Pending);
        Pair("Standard ready", "Completion ready", ECompletionPhase::Ready);
        Pair("Standard consume", "Completion consume", ECompletionPhase::Consume);
        Pair("Standard full", "Completion full", ECompletionPhase::Full);
        std::cout << "\nCompletion benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Completion benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
