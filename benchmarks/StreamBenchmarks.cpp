#include "StreamBenchmarkOperations.hpp"

#if defined(UE_STREAMS_ALLOCATION_BENCHMARK)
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
    using bench::EStreamPhase;

    constexpr std::size_t StateCount = 32;
    using States = std::array<bench::SStreamState, StateCount>;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool IsRepeatable(EStreamPhase phase)
    {
        return phase == EStreamPhase::ReuseSmall || phase == EStreamPhase::ReuseLarge ||
               phase == EStreamPhase::Full || phase == EStreamPhase::Empty ||
               phase == EStreamPhase::ClosedWrite || phase == EStreamPhase::Eof;
    }

    template <typename TPrepare, typename TRun>
    void Measure(std::string_view name, EStreamPhase phase, bool native, TPrepare prepare, TRun run)
    {
        const std::size_t repetitions = IsRepeatable(phase) ? 64U : 1U;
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
                    Require(observed == 1U, "Invalid stream operation result");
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
#if defined(UE_STREAMS_ALLOCATION_BENCHMARK)
        States states{};
        prepareBatch(states);
        bench::SAllocationStats stats{};
        std::uint64_t sum = 0;
        {
            const bench::AllocationScope scope{stats};
            sum = batch(states);
        }
        Require(sum == expected, "Allocation checksum mismatch");
        if (native && phase != EStreamPhase::Create)
        {
            Require(stats.Allocations == 0, "Prepared native stream operation allocated");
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
        const auto bytes = bench::StreamTransferredBytes(phase);
        if (bytes != 0)
        {
            std::cout << "  Transferred bytes/path: " << bytes << '\n'
                      << "  Median throughput (decimal MB/s): "
                      << static_cast<double>(bytes) * 1000.0 / samples[3] << '\n';
        }
#endif
        std::cout << "  Checksum per batch: " << expected << '\n';
    }

    void Pair(std::string_view standard, std::string_view native, EStreamPhase phase)
    {
        Measure(standard, phase, false, bench::PrepareStandardStream, bench::RunStandardStream);
        Measure(native, phase, true, bench::PrepareNativeStream, bench::RunNativeStream);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_STREAMS_ALLOCATION_BENCHMARK)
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
        bench::SAllocationStats creation{};
        {
            const bench::AllocationScope scope{creation};
            const auto result = bench::TryCreateNativeStream(bench::StreamCapacity);
            Require(result.has_value(), "Creation control failed");
        }
        Require(creation.Attempts >= 2 && creation.Allocations == creation.Deallocations,
                "Creation balance mismatch");
        for (std::uint64_t attempt = 1; attempt <= creation.Attempts; ++attempt)
        {
            bench::SAllocationStats injected{};
            injected.FailOnAttempt = attempt;
            {
                const bench::AllocationScope scope{injected};
                const auto result = bench::TryCreateNativeStream(bench::StreamCapacity);
                Require(!result && result.error() == std::errc::not_enough_memory,
                        "Creation failure contract");
            }
            Require(injected.Attempts == attempt && injected.Allocations == injected.Deallocations,
                    "Partial creation leaked");
        }
        const auto retry = bench::TryCreateNativeStream(bench::StreamCapacity);
        Require(retry.has_value(), "Creation recovery failed");
        std::cout << "Creation allocation failures injected: " << creation.Attempts << '\n';
#else
        std::cout << std::fixed << std::setprecision(3);
#endif
        std::cout << "Standard stream size/alignment: " << sizeof(bench::ReferenceByteStream) << '/'
                  << alignof(bench::ReferenceByteStream) << '\n'
                  << "Native stream size/alignment: " << sizeof(ue::execution::ByteStream) << '/'
                  << alignof(ue::execution::ByteStream) << '\n'
                  << "Benchmark capacity: " << bench::StreamCapacity << "\nBenchmark cases: 24\n";
        Pair("Standard create", "Stream create", EStreamPhase::Create);
        Pair("Standard write", "Stream write", EStreamPhase::Write);
        Pair("Standard read", "Stream read", EStreamPhase::Read);
        Pair("Standard partial write", "Stream partial write", EStreamPhase::PartialWrite);
        Pair("Standard partial read", "Stream partial read", EStreamPhase::PartialRead);
        Pair("Standard full", "Stream full", EStreamPhase::Full);
        Pair("Standard empty", "Stream empty", EStreamPhase::Empty);
        Pair("Standard close", "Stream close", EStreamPhase::Close);
        Pair("Standard closed write", "Stream closed write", EStreamPhase::ClosedWrite);
        Pair("Standard EOF", "Stream EOF", EStreamPhase::Eof);
        Pair("Standard reuse 64", "Stream reuse 64", EStreamPhase::ReuseSmall);
        Pair("Standard reuse 3000", "Stream reuse 3000", EStreamPhase::ReuseLarge);
        std::cout << "\nByte stream benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Byte stream benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
