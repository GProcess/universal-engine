#include "ResolutionBenchmarkOperations.hpp"

#if defined(UE_RESOLUTION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"

#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace
{
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;

    using ue::benchmarks::EResolutionCase;
    using ue::benchmarks::RunResolutionCase;
    using ue::benchmarks::SResolutionBenchmarkContext;

    constexpr std::array<std::size_t, 4> ScopeSizes{1, 16, 256, 1024};

    struct SCase
    {
        EResolutionCase Operation;
        std::string_view Name;
    };

    constexpr std::array FixedCases{
        SCase{EResolutionCase::CompareExact, "Exact contract comparison"},
        SCase{EResolutionCase::CompareIndependent, "Independent contract comparison"},
        SCase{EResolutionCase::ReferenceBinding, "Reference structural binding"},
        SCase{EResolutionCase::CreateBinding, "Create binding"},
        SCase{EResolutionCase::CheckBinding, "Check binding associations"},
        SCase{EResolutionCase::AssessMandatory, "Assess mandatory property"}};

    constexpr std::array ScopeCases{
        SCase{EResolutionCase::ExplicitHit, "Explicit hit"},
        SCase{EResolutionCase::ExplicitMiss, "Explicit miss"},
        SCase{EResolutionCase::AutomaticUnique, "Automatic unique"},
        SCase{EResolutionCase::AutomaticAmbiguous, "Automatic without preference"},
        SCase{EResolutionCase::AutomaticPreferred, "Automatic with preference"},
        SCase{EResolutionCase::AutomaticRejected, "Automatic all unavailable"},
        SCase{EResolutionCase::AutomaticNoMatch, "Automatic no match"}};

#if defined(UE_RESOLUTION_ALLOCATION_BENCHMARK)
    using ue::benchmarks::AllocationScope;
    using ue::benchmarks::SAllocationStats;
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

    ue::TResult<contracts::SPropertyAssessment>
    AssessSupport(const contributions::SContributionRegistration& candidate,
                  const contracts::ContractDescriptor&, const contracts::ContractProperty&)
    {
        return contracts::SPropertyAssessment{
            .Supported = candidate.Contribution.Descriptor().Version().Major == 1};
    }

#if defined(UE_RESOLUTION_ALLOCATION_BENCHMARK)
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

    std::size_t IterationsFor(std::size_t count)
    {
#if defined(UE_RESOLUTION_ALLOCATION_BENCHMARK)
        static_cast<void>(count);
        return 1'000;
#else
        return count == 1 ? 65'536 : 524'288 / count;
#endif
    }

    void Measure(SCase current, const SResolutionBenchmarkContext& context, std::size_t iterations)
    {
        const auto runBatch = [&]()
        {
            std::uint64_t checksum = 0;

            for (std::size_t i = 0; i < iterations; ++i)
            {
                checksum +=
                    static_cast<std::uint64_t>(RunResolutionCase(current.Operation, context, i));
            }

            return checksum;
        };

        Require(runBatch() == iterations, "Unexpected warm-up checksum");

        std::cout << "\nBenchmark: " << current.Name << '\n'
                  << "  Iterations: " << iterations << '\n';

#if defined(UE_RESOLUTION_ALLOCATION_BENCHMARK)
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

        Require(stats.Allocations == 0 && stats.RequestedBytes == 0 && stats.Deallocations == 0,
                "Unexpected allocation in preconstructed resolution workload");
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

    void BenchmarkScope(std::size_t count)
    {
        using contributions::EContributionAvailability;
        using contributions::SContributionRegistration;

        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("benchmark.integer").value(), {1, 0, 0})
                .value();
        const auto representation =
            information::NativeRepresentation::Create<int>(
                information::RepresentationDescriptor::Create(
                    information::RepresentationId::Parse("benchmark.integer.native").value(),
                    {1, 0, 0}, semantic)
                    .value())
                .value();
        const auto signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("benchmark.operation").value(), {1, 0, 0})
                    .value(),
                {contracts::InformationRequirement::Create(
                     "input", representation, contracts::EInformationPresence::Required)
                     .value()},
                {contracts::InformationRequirement::Create(
                     "output", representation, contracts::EInformationPresence::Required)
                     .value()})
                .value();
        const auto independent = signature;
        const auto contract = contracts::ContractView::Create(signature).value();
        const auto independentContract = contracts::ContractView::Create(independent).value();

        const auto property =
            contracts::ContractProperty::Create(
                information::ContractPropertyId::Parse("benchmark.support").value(),
                contracts::EContractPropertyKind::Guarantee,
                contracts::EPropertyRequirement::RequireSupport)
                .value();
        const auto declarations =
            contracts::ContractDeclarations::Create(signature.Descriptor(), {property}).value();
        const auto mandatoryContract =
            contracts::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();

        const auto id = information::ContributionId::Parse("benchmark.contribution").value();
        const auto missing = information::ContributionId::Parse("benchmark.missing").value();
        const auto kind = information::ContributionKindId::Parse("benchmark.behavior").value();

        std::vector<contributions::ContributionDescriptor> descriptors;
        descriptors.reserve(count);

        for (std::size_t i = 0; i < count; ++i)
        {
            descriptors.push_back(contributions::ContributionDescriptor::Create(
                                      id, {static_cast<std::uint32_t>(i + 1), 0, 0}, kind)
                                      .value());
        }

        std::vector<SContributionRegistration> available;
        std::vector<SContributionRegistration> unavailable;
        available.reserve(count);
        unavailable.reserve(count);

        for (const auto& descriptor : descriptors)
        {
            const auto view = contributions::ContributionView::Create(descriptor, contract).value();
            available.push_back({view, EContributionAvailability::Available});
            unavailable.push_back({view, EContributionAvailability::Unavailable});
        }

        const auto binding =
            contributions::ContributionBinding::Create(contract, available.front().Contribution)
                .value();
        const SContributionRegistration mandatory{
            contributions::ContributionView::Create(descriptors.front(), mandatoryContract).value(),
            EContributionAvailability::Available};

        const SResolutionBenchmarkContext context{available,
                                                  unavailable,
                                                  {contract},
                                                  independentContract,
                                                  binding,
                                                  mandatory,
                                                  {mandatoryContract, {}, AssessSupport},
                                                  missing};

        std::cout << "\nScope size: " << count << '\n'
                  << "Registration payload bytes: " << count * sizeof(SContributionRegistration)
                  << '\n'
                  << "Descriptor object bytes: "
                  << count * sizeof(contributions::ContributionDescriptor) << '\n';

        if (count == 1)
        {
            for (const auto current : FixedCases)
            {
                Measure(current, context, IterationsFor(1));
            }
        }

        for (const auto current : ScopeCases)
        {
            Measure(current, context, IterationsFor(count));
        }
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_RESOLUTION_ALLOCATION_BENCHMARK)
        std::cout << "Universal Engine Resolution Allocation Benchmarks\n";
        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3)
                  << "Universal Engine Resolution Timing Benchmarks\n"
                  << "Samples: " << SampleCount << '\n';
#endif

        std::cout << "Binding size: " << sizeof(contributions::ContributionBinding) << " bytes\n"
                  << "Requirements size: " << sizeof(contributions::SResolutionRequirements)
                  << " bytes\n";

        for (const auto count : ScopeSizes)
        {
            BenchmarkScope(count);
        }

        std::cout << "\nResolution benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
