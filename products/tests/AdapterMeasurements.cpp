#include "../development/src/GitObservation.hpp"
#include "../development/src/TestEvidence.hpp"

#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#endif

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
    using namespace ue::development;
    using namespace ue::development::detail;

    // Reference checks for these exact generated workloads, not general parsers.
    constexpr std::size_t Count = 128;
    constexpr unsigned Iterations = 128;

    struct Inputs
    {
        std::array<std::string, Count> Names;
        std::array<std::string_view, Count> Required;
        std::array<STestCase, Count> Tests;
        SToolResult Command;
        std::string Status;

        Inputs()
        {
            Command.ExitCode = 0;
            Command.MayHaveRun = true;
            for (std::size_t index = 0; index < Count; ++index)
            {
                Names[index] = "test." + std::to_string(1000 + index);
                Required[index] = Names[index];
                Tests[index] = {Names[index], ECaseOutcome::Passed};
                Status += "? " + Names[index];
                Status.push_back('\0');
            }
        }
        Inputs(const Inputs&) = delete;
        Inputs& operator=(const Inputs&) = delete;
    };

    template <class Reference, class Actual>
    bool Measure(const char* role, Reference reference, Actual actual)
    {
        if (!reference() || !actual())
            return false;
#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        using namespace ue::benchmarks;
        SAllocationStats control{}, baseline{}, stats{};
        {
            const AllocationScope scope{control};
            // Indirect calls keep the control allocation observable under optimization.
            void* (*volatile allocate)(std::size_t) = ::operator new;
            void (*volatile release)(void*) noexcept = ::operator delete;
            release(allocate(Count));
        }
        if (control.Allocations != 1 || control.Deallocations != 1 ||
            control.RequestedBytes != Count)
            return false;
        const auto track = [](auto& operation, SAllocationStats& counts)
        {
            const AllocationScope scope{counts};
            for (unsigned i = 0; i < Iterations; ++i)
                if (!operation())
                    return false;
            return true;
        };
        if (!track(reference, baseline) || !track(actual, stats))
            return false;
        std::cout << role << " control=" << control.Allocations
                  << " reference=" << baseline.Allocations << " actual=" << stats.Allocations
                  << " bytes=" << stats.RequestedBytes << '\n';
        return !baseline.Allocations && !baseline.Deallocations && !stats.Allocations &&
               !stats.Deallocations;
#else
        const auto sample = [](auto& operation, double& elapsed)
        {
            using Clock = std::chrono::steady_clock;
            const auto start = Clock::now();
            for (unsigned i = 0; i < Iterations; ++i)
                if (!operation())
                    return false;
            elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count() /
                      Iterations;
            return true;
        };
        for (unsigned i = 0; i < 7; ++i)
        {
            double base = 0;
            double current = 0;
            if (!(i % 2 == 0 ? sample(reference, base) && sample(actual, current)
                             : sample(actual, current) && sample(reference, base)))
                return false;
            std::cout << role << " sample=" << i + 1 << " reference_us=" << base
                      << " actual_us=" << current << '\n';
        }
        return true;
#endif
    }

    bool Run()
    {
        const Inputs inputs;
        // Reload the workload address on both paths to prevent loop hoisting.
        const Inputs* volatile source = &inputs;
        const auto referenceTests = [&]
        {
            const auto& data = *source;
            for (std::size_t i = 0; i < Count; ++i)
                if (data.Required[i] != data.Tests[i].Name ||
                    data.Tests[i].Outcome != ECaseOutcome::Passed)
                    return false;
            return true;
        };
        const auto tests = [&]
        {
            const auto& data = *source;
            return ValidateTests(data.Command, {1, 1}, data.Required, {{1, 1}, data.Tests, true}) ==
                   ETestVerdict::Validated;
        };
        const auto referenceStatus = [&]
        {
            const auto& data = *source;
            std::string_view remaining = data.Status;
            for (auto name : data.Required)
            {
                if (!remaining.starts_with("? "))
                    return false;
                remaining.remove_prefix(2);
                const auto end = remaining.find('\0');
                if (end == remaining.npos || remaining.substr(0, end) != name)
                    return false;
                remaining.remove_prefix(end + 1);
            }
            return remaining.empty();
        };
        const auto status = [&]
        {
            const auto& data = *source;
            std::size_t matched = 0;
            const auto visit = [&](const SGitChange& item) noexcept
            {
                if (matched < Count && item.Index == '?' && item.WorkTree == '?' &&
                    item.Path == data.Required[matched])
                    ++matched;
            };
            return git_records::Scan(EGitQuery::Status, data.Status, 40, visit) && matched == Count;
        };
        return Measure("mandatory-tests", referenceTests, tests) &&
               Measure("git-status-scan", referenceStatus, status);
    }
} // namespace

int main()
{
    return Run() ? EXIT_SUCCESS : EXIT_FAILURE;
}
