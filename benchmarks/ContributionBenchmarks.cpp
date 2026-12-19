#include "ContributionBenchmarkOperations.hpp"

#if defined(UE_CONTRIBUTION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"

#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ue::benchmarks
{
    bool RegisterColdContribution(contributions::ContributionCatalog& catalog,
                                  contributions::ContributionView candidate)
    {
        return catalog.Register(candidate).has_value();
    }
} // namespace ue::benchmarks

namespace
{
    using ue::benchmarks::EContributionCase;
    using ue::benchmarks::RunContributionCase;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::ContractView;
    using ue::contributions::ContributionCatalog;
    using ue::contributions::ContributionDescriptor;
    using ue::contributions::ContributionView;
    using ue::contributions::SContributionRegistration;
    using ue::information::ContractId;
    using ue::information::ContributionId;
    using ue::information::ContributionKindId;

    constexpr std::array<std::size_t, 4> CatalogSizes{1, 16, 256, 1024};

    struct SCase
    {
        EContributionCase Operation;
        std::string_view Name;
    };

    constexpr std::array Cases{
        SCase{EContributionCase::FindHit, "Exact lookup hit"},
        SCase{EContributionCase::FindMiss, "Exact lookup miss"},
        SCase{EContributionCase::DiscoverNone, "Discovery zero matches"},
        SCase{EContributionCase::DiscoverOne, "Discovery one match"},
        SCase{EContributionCase::DiscoverAll, "Discovery all matches"},
        SCase{EContributionCase::Duplicate, "Duplicate registration rejection"},
        SCase{EContributionCase::Availability, "Availability update"},
        SCase{EContributionCase::RemoveAndRegister, "Remove front and register again"}};

#if defined(UE_CONTRIBUTION_ALLOCATION_BENCHMARK)
    using ue::benchmarks::AllocationScope;
    using ue::benchmarks::SAllocationStats;

    constexpr std::size_t AllocationIterations = 1'000;
#else
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t SampleCount = 7;
#endif

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

#if defined(UE_CONTRIBUTION_ALLOCATION_BENCHMARK)
    void ValidateInstrumentation()
    {
        SAllocationStats stats{};

        {
            const AllocationScope scope{stats};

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

    template <typename OperationType>
    void Measure(std::string_view name, std::size_t iterations, std::size_t minimumEntries,
                 OperationType operation)
    {
        const auto runBatch = [&]()
        {
            std::uint64_t checksum = 0;

            for (std::size_t i = 0; i < iterations; ++i)
            {
                checksum += static_cast<std::uint64_t>(operation(i));
            }

            return checksum;
        };

        Require(runBatch() == iterations, "Unexpected warm-up checksum");

        std::cout << "\nBenchmark: " << name << '\n'
                  << "  Iterations: " << iterations << '\n'
                  << "  Minimum newly allocated entries per operation: " << minimumEntries << '\n';

#if defined(UE_CONTRIBUTION_ALLOCATION_BENCHMARK)
        SAllocationStats stats{};
        std::uint64_t checksum = 0;

        {
            const AllocationScope scope{stats};

            checksum = runBatch();
        }

        Require(checksum == iterations, "Unexpected allocation benchmark checksum");

        std::cout << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n';

        if (minimumEntries == 0)
        {
            Require(stats.Allocations == 0 && stats.RequestedBytes == 0 && stats.Deallocations == 0,
                    "Unexpected allocation in preconstructed catalog workload");
        }
        else
        {
            const auto minimumBytes = static_cast<std::uint64_t>(minimumEntries) *
                                      sizeof(SContributionRegistration) * iterations;

            Require(stats.Allocations >= iterations && stats.RequestedBytes >= minimumBytes &&
                        stats.Allocations == stats.Deallocations,
                    "Unexpected allocation balance or insufficient observed storage");
        }
#else
        std::array<double, SampleCount> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();
            const auto checksum = runBatch();
            const auto end = Clock::now();

            Require(checksum == iterations, "Unexpected timing benchmark checksum");

            const std::chrono::duration<double, std::nano> elapsed = end - start;

            Require(elapsed.count() > 0.0, "Invalid measurement duration");

            sample = elapsed.count() / static_cast<double>(iterations);
        }

        std::cout << "  Samples (ns/op):";

        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }

        std::cout << '\n';

        std::sort(samples.begin(), samples.end());

        std::cout << "  Minimum (ns/op): " << samples.front() << '\n'
                  << "  Median (ns/op): " << samples[SampleCount / 2] << '\n'
                  << "  Maximum (ns/op): " << samples.back() << '\n';
#endif

        std::cout << "  Checksum per batch: " << iterations << '\n';
    }

    std::size_t IterationsFor(std::size_t count)
    {
#if defined(UE_CONTRIBUTION_ALLOCATION_BENCHMARK)
        static_cast<void>(count);

        return AllocationIterations;
#else
        return count == 1 ? 65'536 : 524'288 / count;
#endif
    }

    std::size_t MinimumAllocatedEntries(EContributionCase operation, std::size_t count)
    {
        if (operation == EContributionCase::DiscoverOne ||
            operation == EContributionCase::ColdRegister)
        {
            return 1;
        }

        return operation == EContributionCase::DiscoverAll ? count : 0;
    }

    void BenchmarkCatalog(std::size_t count)
    {
        const auto signature = ContractSignature::Create(
                                   ContractDescriptor::Create(
                                       ContractId::Parse("benchmark.operation").value(), {1, 0, 0})
                                       .value(),
                                   {}, {})
                                   .value();

        const auto contract = ContractView::Create(signature).value();
        const auto kind = ContributionKindId::Parse("benchmark.behavior").value();
        const auto missing = ContributionId::Parse("benchmark.contribution.missing").value();

        std::vector<ContributionDescriptor> descriptors;
        descriptors.reserve(count);

        for (std::size_t i = 0; i < count; ++i)
        {
            const auto id = "benchmark.contribution.item_" + std::to_string(i);

            descriptors.push_back(
                ContributionDescriptor::Create(ContributionId::Parse(id).value(), {1, 0, 0}, kind)
                    .value());
        }

        std::vector<ContributionView> views;
        views.reserve(count);

        ContributionCatalog catalog;

        for (const auto& descriptor : descriptors)
        {
            views.push_back(ContributionView::Create(descriptor, contract).value());

            Require(catalog.Register(views.back()).has_value(), "Fixture registration failed");
        }

        const auto iterations = IterationsFor(count);

        std::cout << "\nCatalog size: " << count << '\n'
                  << "Registration payload bytes: " << count * sizeof(SContributionRegistration)
                  << '\n'
                  << "Descriptor object bytes: " << count * sizeof(ContributionDescriptor) << '\n';

        const auto run = [&](SCase current)
        {
            Measure(current.Name, iterations, MinimumAllocatedEntries(current.Operation, count),
                    [&](std::size_t i)
                    {
                        return RunContributionCase(current.Operation, catalog, views[i % count],
                                                   missing, count, i);
                    });

            Require(catalog.Entries().size() == count, "Catalog size changed");
        };

        for (const auto current : Cases)
        {
            run(current);
        }

        if (count == 1)
        {
            run({EContributionCase::ColdRegister, "Cold single registration and destruction"});
        }
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_CONTRIBUTION_ALLOCATION_BENCHMARK)
        std::cout << "Universal Engine Contribution Allocation Benchmarks\n";

        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3)
                  << "Universal Engine Contribution Timing Benchmarks\n"
                  << "Samples: " << SampleCount << '\n';
#endif

        std::cout << "ContributionView size: " << sizeof(ContributionView) << " bytes\n"
                  << "Registration size: " << sizeof(SContributionRegistration) << " bytes\n"
                  << "ContributionCatalog size: " << sizeof(ContributionCatalog) << " bytes\n";

        for (const auto count : CatalogSizes)
        {
            BenchmarkCatalog(count);
        }

        std::cout << "\nContribution benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
