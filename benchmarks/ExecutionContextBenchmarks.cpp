#include "ExecutionContextBenchmarkOperations.hpp"

#if defined(UE_EXECUTION_CONTEXT_ALLOCATION_BENCHMARK)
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
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace
{
    namespace bench = ue::benchmarks;
    using ue::authority::AuthorityGrant;
    using ue::authority::AuthorityScopeView;
    using ue::information::ValueView;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void Measure(std::string_view name, const bench::SContextInput& input, bench::TContextRun run,
                 std::uint64_t signature, std::size_t timingIterations)
    {
#if defined(UE_EXECUTION_CONTEXT_ALLOCATION_BENCHMARK)
        const std::size_t iterations = 1000;
        static_cast<void>(timingIterations);
#else
        const std::size_t iterations = timingIterations;
#endif
        const auto batch = [&]()
        {
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < iterations; ++i)
            {
                const auto observed = run(input);
                if (observed != signature)
                {
                    return std::uint64_t{0};
                }
                sum += observed;
            }
            return sum;
        };
        const auto expected = signature * iterations;
        Require(batch() == expected, "Warm-up checksum mismatch");
        std::cout << "\nBenchmark: " << name << '\n'
                  << "  Parent size: " << input.Parent.size() << '\n'
                  << "  Selected size: " << input.Selected.size() << '\n'
                  << "  Iterations: " << iterations << '\n';
#if defined(UE_EXECUTION_CONTEXT_ALLOCATION_BENCHMARK)
        bench::SAllocationStats stats{};
        std::uint64_t sum = 0;
        {
            const bench::AllocationScope scope{stats};
            sum = batch();
        }
        Require(sum == expected, "Allocation checksum mismatch");
        Require(stats.Allocations == 0 && stats.RequestedBytes == 0 && stats.Deallocations == 0,
                "Unexpected execution context allocation");
        std::cout << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n';
#else
        std::array<double, 7> samples{};
        for (auto& sample : samples)
        {
            const auto start = std::chrono::steady_clock::now();
            const auto sum = batch();
            const auto end = std::chrono::steady_clock::now();
            Require(sum == expected, "Timing checksum mismatch");
            const std::chrono::duration<double, std::nano> elapsed = end - start;
            Require(elapsed.count() > 0.0, "Invalid duration");
            sample = elapsed.count() / static_cast<double>(iterations);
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

    void Pair(std::string_view nativeName, std::string_view contextName,
              const bench::SContextInput& input, bool forward, bool accepted,
              std::size_t iterations)
    {
        const auto size = forward ? input.Parent.size() : input.Selected.size();
        const std::uint64_t signature = accepted ? 42U + size : 1U;
        Measure(nativeName, input, forward ? bench::NativeForward : bench::NativeRestrict,
                signature, iterations);
        Measure(contextName, input, forward ? bench::ContextForward : bench::ContextRestrict,
                signature, iterations);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_EXECUTION_CONTEXT_ALLOCATION_BENCHMARK)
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
        const int metadata = 42;
        const std::array<AuthorityGrant, 256> grants{};
        const AuthorityGrant foreign;
        std::vector<std::reference_wrapper<const AuthorityGrant>> refs;
        refs.reserve(grants.size());
        for (const auto& grant : grants)
        {
            refs.push_back(std::cref(grant));
        }
        const AuthorityScopeView parent{refs};
        const auto one = parent.first(1);
        const auto sixteen = parent.first(16);
        const auto tail = parent.last(16);
        auto refused =
            std::vector<std::reference_wrapper<const AuthorityGrant>>{tail.begin(), tail.end()};
        refused.push_back(std::cref(foreign));
        std::vector<std::reference_wrapper<const AuthorityGrant>> reversed{sixteen.rbegin(),
                                                                           sixteen.rend()};
        const auto info = ValueView::Borrow(metadata);
        std::cout << "Benchmark cases: 16\n"
                  << "ExecutionContextView: size=" << sizeof(ue::execution::ExecutionContextView)
                  << ", alignment=" << alignof(ue::execution::ExecutionContextView) << " bytes\n";
        Pair("Native forward 1", "Context forward 1", {info, one, {}}, true, true, 1048576);
        Pair("Native forward 256", "Context forward 256", {info, parent, {}}, true, true, 1048576);
        Pair("Native empty subset", "Context empty subset", {info, parent, {}}, false, true,
             1048576);
        Pair("Native subset 1/1", "Context subset 1/1", {info, one, one}, false, true, 1048576);
        Pair("Native reverse 16/16", "Context reverse 16/16", {info, sixteen, reversed}, false,
             true, 131072);
        Pair("Native last 1/256", "Context last 1/256", {info, parent, parent.last(1)}, false, true,
             131072);
        Pair("Native tail 16/256", "Context tail 16/256", {info, parent, tail}, false, true, 16384);
        Pair("Native foreign last", "Context foreign last", {info, parent, refused}, false, false,
             16384);
        std::cout << "\nExecution context benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Execution context benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
