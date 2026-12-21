#include "MessageBenchmarkOperations.hpp"

#if defined(UE_MESSAGES_ALLOCATION_BENCHMARK)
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
    using bench::EMessagePhase;

    constexpr std::size_t StateCount = 256;
    using States = std::array<bench::SMessageState, StateCount>;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool IsRepeatable(EMessagePhase phase)
    {
        return phase == EMessagePhase::Reuse || phase == EMessagePhase::Full ||
               phase == EMessagePhase::Empty || phase == EMessagePhase::Closed;
    }

    template <typename TPrepare, typename TRun>
    void Measure(std::string_view name, EMessagePhase phase, bool native, TPrepare prepare,
                 TRun run)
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
#if defined(UE_MESSAGES_ALLOCATION_BENCHMARK)
        States states{};
        prepareBatch(states);
        bench::SAllocationStats stats{};
        std::uint64_t sum = 0;
        {
            const bench::AllocationScope scope{stats};
            sum = batch(states);
        }
        Require(sum == expected, "Allocation checksum mismatch");
        if (native && phase != EMessagePhase::Create)
        {
            Require(stats.Allocations == 0, "Prepared native channel operation allocated");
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

    void Pair(std::string_view standard, std::string_view native, EMessagePhase phase)
    {
        Measure(standard, phase, false, bench::PrepareStandardMessage,
                bench::RunStandardMessage);
        Measure(native, phase, true, bench::PrepareNativeMessage, bench::RunNativeMessage);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_MESSAGES_ALLOCATION_BENCHMARK)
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
        std::cout << "Standard channel size/alignment: " << sizeof(bench::ReferenceMessageChannel)
                  << '/' << alignof(bench::ReferenceMessageChannel) << '\n'
                  << "Native channel size/alignment: " << sizeof(bench::NativeMessageChannel)
                  << '/' << alignof(bench::NativeMessageChannel) << '\n'
                  << "Benchmark capacity: 8\nBenchmark cases: 16\n";
#if defined(UE_MESSAGES_ALLOCATION_BENCHMARK)
        bench::SAllocationStats successful{};
        {
            const bench::AllocationScope scope{successful};
            const auto created = bench::NativeMessageChannel::Create(8);
            Require(created.has_value(), "Allocation control creation failed");
        }
        Require(successful.Attempts >= 2 && successful.Allocations == successful.Deallocations,
                "Creation allocation control mismatch");
        for (std::uint64_t attempt = 1; attempt <= successful.Attempts; ++attempt)
        {
            bench::SAllocationStats injected{};
            injected.FailOnAttempt = attempt;
            {
                const bench::AllocationScope scope{injected};
                const auto result = bench::NativeMessageChannel::Create(8);
                Require(!result && result.error() == std::errc::not_enough_memory,
                        "Allocation failure did not preserve creation contract");
            }
            Require(injected.Attempts == attempt && injected.Allocations == injected.Deallocations,
                    "Partial creation leaked tracked storage");
        }
        std::cout << "Creation allocation failures injected: " << successful.Attempts << '\n';
#endif
        Pair("Standard create", "Channel create", EMessagePhase::Create);
        Pair("Standard send", "Channel send", EMessagePhase::Send);
        Pair("Standard receive", "Channel receive", EMessagePhase::Receive);
        Pair("Standard full rejection", "Channel full rejection", EMessagePhase::Full);
        Pair("Standard empty rejection", "Channel empty rejection", EMessagePhase::Empty);
        Pair("Standard closed rejection", "Channel closed rejection", EMessagePhase::Closed);
        Pair("Standard reuse", "Channel reuse", EMessagePhase::Reuse);
        Pair("Standard close", "Channel close", EMessagePhase::Close);
        std::cout << "\nMessage channel benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Message channel benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
