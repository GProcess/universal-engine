#include "InvocationBenchmarkOperations.hpp"

#if defined(UE_INVOCATION_ALLOCATION_BENCHMARK)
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
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/invocation/Invocation.hpp>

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
    namespace invocation = ue::invocation;
    namespace benchmarks = ue::benchmarks;

    using benchmarks::EInvocationCase;
    using benchmarks::RunInvocationCase;
    using benchmarks::SInvocationBenchmarkContext;

    constexpr std::array<std::size_t, 4> ScopeSizes{1, 16, 256, 1024};
    constexpr contracts::SContractDeclarationCoverage CompleteCoverage{
        .Effects = contracts::EDeclarationCoverage::Complete,
        .Authority = contracts::EDeclarationCoverage::Complete};

    struct SCase
    {
        EInvocationCase Operation;
        std::string_view Name;
        unsigned int ValueIncrement;
        bool AllocationFree;
    };

    constexpr std::array FixedCases{
        SCase{EInvocationCase::DirectScalar, "Direct native scalar", 1, true},
        SCase{EInvocationCase::DirectPayload, "Direct owned payload", 1, false},
        SCase{EInvocationCase::DirectOwned, "Direct callable with output builder", 1, false},
        SCase{EInvocationCase::CheckEndpoint, "Check endpoint binding", 0, true},
        SCase{EInvocationCase::Admit, "Admission accepted", 0, true},
        SCase{EInvocationCase::RefuseAdmission, "Admission refused", 0, true},
        SCase{EInvocationCase::InvokeNoOutput, "Checked invocation without outputs", 0, true},
        SCase{EInvocationCase::InvokeDenied, "Checked invocation denied", 0, true},
        SCase{EInvocationCase::InvokeUnassessed, "Checked invocation without evidence", 0, true},
        SCase{EInvocationCase::InvokeOwned, "Checked invocation with owned output", 1, false},
        SCase{EInvocationCase::InvokeInvalidOutput, "Checked invocation invalid output", 0, false},
        SCase{EInvocationCase::Compose, "Compose two checked invocations", 2, false}};

    constexpr std::array ScopeCases{
        SCase{EInvocationCase::LookupHit, "Endpoint lookup hit", 0, true},
        SCase{EInvocationCase::LookupMiss, "Endpoint lookup miss", 0, true},
        SCase{EInvocationCase::LookupAmbiguous, "Endpoint lookup ambiguous", 0, true},
        SCase{EInvocationCase::ResolvedInvoke, "Resolve bind find invoke", 1, false}};

#if defined(UE_INVOCATION_ALLOCATION_BENCHMARK)
    using benchmarks::AllocationScope;
    using benchmarks::SAllocationStats;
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

#if defined(UE_INVOCATION_ALLOCATION_BENCHMARK)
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
#if defined(UE_INVOCATION_ALLOCATION_BENCHMARK)
        static_cast<void>(count);
        return 1'000;
#else
        return count == 1 ? 65'536 : 524'288 / count;
#endif
    }

    std::uint64_t ExpectedValue(SCase current, std::size_t iteration) noexcept
    {
        return current.ValueIncrement == 0
                   ? 1
                   : static_cast<std::uint64_t>(iteration % 1024) + current.ValueIncrement;
    }

    void Measure(SCase current, const SInvocationBenchmarkContext& context, std::size_t iterations)
    {
        std::uint64_t expected = 0;

        for (std::size_t i = 0; i < iterations; ++i)
        {
            expected += ExpectedValue(current, i);
        }

        const auto runBatch = [&]()
        {
            std::uint64_t checksum = 0;

            for (std::size_t i = 0; i < iterations; ++i)
            {
                const auto value = RunInvocationCase(current.Operation, context, i);

                if (value != ExpectedValue(current, i))
                {
                    return std::uint64_t{0};
                }

                checksum += value;
            }

            return checksum;
        };

        Require(runBatch() == expected, "Unexpected warm-up checksum");

        std::cout << "\nBenchmark: " << current.Name << '\n'
                  << "  Iterations: " << iterations << '\n';

#if defined(UE_INVOCATION_ALLOCATION_BENCHMARK)
        SAllocationStats stats{};
        std::uint64_t checksum = 0;

        {
            const AllocationScope scope{stats};
            checksum = runBatch();
        }

        Require(checksum == expected, "Unexpected allocation benchmark checksum");
        Require(stats.Allocations == stats.Deallocations, "Unbalanced tracked allocations");

        if (current.AllocationFree)
        {
            Require(stats.Allocations == 0 && stats.RequestedBytes == 0,
                    "Unexpected allocation in allocation-free invocation workload");
        }

        std::cout << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n';
#else
        std::array<double, SampleCount> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();
            const auto checksum = runBatch();
            const auto end = Clock::now();

            Require(checksum == expected, "Unexpected timing benchmark checksum");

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

        std::cout << "  Checksum per batch: " << expected << '\n';
    }

    void BenchmarkScope(std::size_t count)
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("benchmark.invocation").value(), {1, 0, 0})
                .value();
        const auto representation =
            information::NativeRepresentation::Create<int>(
                information::RepresentationDescriptor::Create(
                    information::RepresentationId::Parse("benchmark.invocation.native").value(),
                    {1, 0, 0}, semantic)
                    .value())
                .value();
        const auto requirement =
            contracts::InformationRequirement::Create("value", representation,
                                                      contracts::EInformationPresence::Required)
                .value();
        const auto descriptor =
            contracts::ContractDescriptor::Create(
                information::ContractId::Parse("benchmark.invocation").value(), {1, 0, 0})
                .value();
        const auto signature =
            contracts::ContractSignature::Create(descriptor, {requirement}, {requirement}).value();
        const auto noOutputSignature =
            contracts::ContractSignature::Create(descriptor, {requirement}, {}).value();
        const auto property =
            contracts::ContractProperty::Create(
                information::ContractPropertyId::Parse("benchmark.support").value(),
                contracts::EContractPropertyKind::Guarantee,
                contracts::EPropertyRequirement::RequireSupport)
                .value();
        const auto declarations = contracts::ContractDeclarations::Create(
                                      signature.Descriptor(), {property}, CompleteCoverage)
                                      .value();
        const auto noOutputDeclarations = contracts::ContractDeclarations::Create(
                                              noOutputSignature.Descriptor(), {}, CompleteCoverage)
                                              .value();
        const auto contract =
            contracts::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();
        const auto noOutputContract =
            contracts::ContractView::Create(noOutputSignature,
                                            {.Declarations = std::cref(noOutputDeclarations)})
                .value();

        const auto id = information::ContributionId::Parse("benchmark.invocation.native").value();
        const auto kind = information::ContributionKindId::Parse("benchmark.behavior").value();
        const auto missingId = information::ContributionId::Parse("benchmark.missing").value();

        std::vector<contributions::ContributionDescriptor> descriptors;
        descriptors.reserve(count);

        for (std::size_t i = 0; i < count; ++i)
        {
            descriptors.push_back(contributions::ContributionDescriptor::Create(
                                      id, {static_cast<std::uint32_t>(i + 1), 0, 0}, kind)
                                      .value());
        }

        std::vector<contributions::SContributionRegistration> registrations;
        std::vector<invocation::InvocationEndpoint> endpoints;
        registrations.reserve(count);
        endpoints.reserve(count);

        const auto state = information::ValueView::Borrow(representation);

        for (const auto& contribution : descriptors)
        {
            const auto view =
                contributions::ContributionView::Create(contribution, contract).value();
            registrations.push_back({view, contributions::EContributionAvailability::Available});
            endpoints.push_back(
                invocation::InvocationEndpoint::Create(view, benchmarks::ExecuteValue, state)
                    .value());
        }

        const auto selected = registrations.back().Contribution;
        const auto binding = contributions::ContributionBinding::Create(contract, selected).value();
        const auto missing =
            contributions::ContributionDescriptor::Create(missingId, {1, 0, 0}, kind).value();
        const auto missingView = contributions::ContributionView::Create(missing, contract).value();
        const auto missingBinding =
            contributions::ContributionBinding::Create(contract, missingView).value();
        const auto noOutputView =
            contributions::ContributionView::Create(descriptors.back(), noOutputContract).value();
        const auto noOutputBinding =
            contributions::ContributionBinding::Create(noOutputContract, noOutputView).value();
        const auto noOutputEndpoint =
            invocation::InvocationEndpoint::Create(noOutputView, benchmarks::ExecuteNoOutput, state)
                .value();
        const auto invalidOutputEndpoint = invocation::InvocationEndpoint::Create(
                                               selected, benchmarks::ExecuteInvalidOutput, state)
                                               .value();

        const std::vector duplicates(count, endpoints.back());
        const SInvocationBenchmarkContext context{
            representation,
            binding,
            missingBinding,
            noOutputBinding,
            endpoints.back(),
            noOutputEndpoint,
            invalidOutputEndpoint,
            endpoints,
            duplicates,
            registrations,
            {contract, {}, benchmarks::AssessResolutionSupport}};

        std::cout << "\nScope size: " << count << '\n'
                  << "Endpoint payload bytes: " << count * sizeof(invocation::InvocationEndpoint)
                  << '\n';

        if (count == 1)
        {
            for (const auto current : FixedCases)
            {
                Measure(current, context, IterationsFor(1));
            }
        }

        for (const auto current : ScopeCases)
        {
            if (count == 1 && current.Operation == EInvocationCase::LookupAmbiguous)
            {
                continue;
            }

            Measure(current, context, IterationsFor(count));
        }
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_INVOCATION_ALLOCATION_BENCHMARK)
        std::cout << "Universal Engine Invocation Allocation Benchmarks\n";
        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3)
                  << "Universal Engine Invocation Timing Benchmarks\n"
                  << "Samples: " << SampleCount << '\n';
#endif

        std::cout << "Endpoint size: " << sizeof(invocation::InvocationEndpoint) << " bytes\n"
                  << "Outputs size: " << sizeof(invocation::InvocationOutputs) << " bytes\n"
                  << "Result size: " << sizeof(invocation::InvocationResult) << " bytes\n";

        for (const auto count : ScopeSizes)
        {
            BenchmarkScope(count);
        }

        std::cout << "\nInvocation benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
