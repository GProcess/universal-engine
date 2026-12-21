#include "EventBenchmarkOperations.hpp"

#if defined(UE_EVENTS_ALLOCATION_BENCHMARK)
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
    using bench::EEventPhase;

    constexpr std::size_t StateCount = 256;
    using States = std::array<bench::SEventState, StateCount>;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool IsRepeatable(EEventPhase phase)
    {
        return phase == EEventPhase::Reuse || phase == EEventPhase::Zero ||
               phase == EEventPhase::Saturated;
    }

    template <typename TPrepare, typename TRun>
    void Measure(std::string_view name, EEventPhase phase, bool native, TPrepare prepare,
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
                    Require(observed == 1U, "Invalid event operation result");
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
#if defined(UE_EVENTS_ALLOCATION_BENCHMARK)
        States states{};
        prepareBatch(states);
        bench::SAllocationStats stats{};
        std::uint64_t sum = 0;
        {
            const bench::AllocationScope scope{stats};
            sum = batch(states);
        }
        Require(sum == expected, "Allocation checksum mismatch");
        if (native && phase != EEventPhase::Create && phase != EEventPhase::Subscribe)
        {
            Require(stats.Allocations == 0, "Prepared native event operation allocated");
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

    void Pair(std::string_view standard, std::string_view native, EEventPhase phase)
    {
        Measure(standard, phase, false, bench::PrepareStandardEvent, bench::RunStandardEvent);
        Measure(native, phase, true, bench::PrepareNativeEvent, bench::RunNativeEvent);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_EVENTS_ALLOCATION_BENCHMARK)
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
        std::cout << "Standard source size/alignment: " << sizeof(bench::ReferenceEventSource)
                  << '/' << alignof(bench::ReferenceEventSource) << '\n'
                  << "Native source size/alignment: " << sizeof(bench::NativeEventSource)
                  << '/' << alignof(bench::NativeEventSource) << '\n'
                  << "Benchmark capacity: 8; maximum subscriptions: 4\nBenchmark cases: 20\n";
#if defined(UE_EVENTS_ALLOCATION_BENCHMARK)
        bench::SAllocationStats creation{};
        {
            const bench::AllocationScope scope{creation};
            const auto result = bench::TryCreateNativeEvent(4, 8);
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
                const auto result = bench::TryCreateNativeEvent(4, 8);
                Require(!result && result.error() == std::errc::not_enough_memory,
                        "Creation failure contract");
            }
            Require(injected.Attempts == attempt && injected.Allocations == injected.Deallocations,
                    "Partial creation leaked");
        }
        auto source = bench::TryCreateNativeEvent(1, 8);
        Require(source.has_value(), "Subscription control source failed");
        bench::SAllocationStats subscription{};
        {
            const bench::AllocationScope scope{subscription};
            const auto result = bench::TrySubscribeNativeEvent(**source);
            Require(result.has_value(), "Subscription control failed");
            Require((*source)->Unsubscribe(*result).has_value(), "Retirement control failed");
        }
        Require(subscription.Attempts >= 2 &&
                    subscription.Allocations == subscription.Deallocations,
                "Subscription balance mismatch");
        for (std::uint64_t attempt = 1; attempt <= subscription.Attempts; ++attempt)
        {
            bench::SAllocationStats injected{};
            injected.FailOnAttempt = attempt;
            {
                const bench::AllocationScope scope{injected};
                const auto result = bench::TrySubscribeNativeEvent(**source);
                Require(!result && result.error() == std::errc::not_enough_memory,
                        "Subscription failure contract");
            }
            Require(injected.Attempts == attempt && injected.Allocations == injected.Deallocations,
                    "Partial subscription leaked");
            const auto retry = bench::TrySubscribeNativeEvent(**source);
            Require(retry.has_value(), "Failed subscription occupied slot");
            Require((*source)->Unsubscribe(*retry).has_value(), "Retry retirement failed");
        }
        std::cout << "Creation allocation failures injected: " << creation.Attempts << '\n'
                  << "Subscription allocation failures injected: " << subscription.Attempts << '\n';
#endif
        Pair("Standard create", "Source create", EEventPhase::Create);
        Pair("Standard subscribe", "Source subscribe", EEventPhase::Subscribe);
        Pair("Standard unsubscribe", "Source unsubscribe", EEventPhase::Unsubscribe);
        Pair("Standard publish zero", "Source publish zero", EEventPhase::Zero);
        Pair("Standard publish one", "Source publish one", EEventPhase::One);
        Pair("Standard publish four", "Source publish four", EEventPhase::Four);
        Pair("Standard receive", "Source receive", EEventPhase::Receive);
        Pair("Standard saturation", "Source saturation", EEventPhase::Saturated);
        Pair("Standard reuse", "Source reuse", EEventPhase::Reuse);
        Pair("Standard close", "Source close", EEventPhase::Close);
        std::cout << "\nEvent source benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Event source benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
