#include "DynamicFoundationBenchmarkOperations.hpp"

#if defined(UE_DYNAMIC_FOUNDATION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <ue/authority/EffectBindings.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
    namespace authority = ue::authority;
    namespace benchmarks = ue::benchmarks;
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using benchmarks::EFoundationCase;
    using benchmarks::SFoundationContext;

    struct SCase
    {
        EFoundationCase Operation;
        std::string_view Name;
        bool Scalar;
        bool AllocationFree;
    };

    constexpr std::array Cases{
        SCase{EFoundationCase::Metadata, "Metadata construction", false, false},
        SCase{EFoundationCase::RegisterDiscover, "Register and discover", false, false},
        SCase{EFoundationCase::ResolveBind, "Resolve bind find", false, false},
        SCase{EFoundationCase::NativeScalar, "Native scalar reference", true, true},
        SCase{EFoundationCase::NativeOwned, "Native callable owned output", true, false},
        SCase{EFoundationCase::NativeAdapted, "Native conversion and owned output", true, false},
        SCase{EFoundationCase::DynamicBound, "Bound dynamic invocation", true, false},
        SCase{EFoundationCase::DynamicAdapted, "Adapt and invoke dynamic", true, false},
        SCase{EFoundationCase::ProtectedBound, "Bound protected invocation", true, false},
        SCase{EFoundationCase::ProtectedAdapted, "Adapt and invoke protected", true, false}};

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

#if defined(UE_DYNAMIC_FOUNDATION_ALLOCATION_BENCHMARK)
    void ValidateInstrumentation()
    {
        benchmarks::SAllocationStats stats{};

        {
            const benchmarks::AllocationScope scope{stats};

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

    std::uint64_t Expected(SCase current, std::size_t iteration) noexcept
    {
        return current.Scalar ? static_cast<std::uint64_t>(iteration % 1024) + 1 : 1;
    }

    void Measure(SCase current, const SFoundationContext& context)
    {
#if defined(UE_DYNAMIC_FOUNDATION_ALLOCATION_BENCHMARK)
        constexpr std::size_t iterations = 1'000;
#else
        const std::size_t iterations =
            current.Operation == EFoundationCase::NativeScalar ? 1'048'576 : 131'072;
#endif

        std::uint64_t expected = 0;

        for (std::size_t i = 0; i < iterations; ++i)
        {
            expected += Expected(current, i);
        }

        const auto runBatch = [&]()
        {
            std::uint64_t checksum = 0;

            for (std::size_t i = 0; i < iterations; ++i)
            {
                const auto value = benchmarks::RunFoundationCase(current.Operation, context, i);

                if (value != Expected(current, i))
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

#if defined(UE_DYNAMIC_FOUNDATION_ALLOCATION_BENCHMARK)
        benchmarks::SAllocationStats stats{};
        std::uint64_t checksum = 0;

        {
            const benchmarks::AllocationScope scope{stats};
            checksum = runBatch();
        }

        Require(checksum == expected, "Unexpected allocation checksum");

        Require(stats.Allocations == stats.Deallocations, "Unbalanced tracked allocations");

        if (current.AllocationFree)
        {
            Require(stats.Allocations == 0 && stats.RequestedBytes == 0,
                    "Unexpected native scalar allocation");
        }

        std::cout << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n';
#else
        using Clock = std::chrono::steady_clock;

        constexpr std::size_t SampleCount = 7;

        std::array<double, SampleCount> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();
            const auto checksum = runBatch();
            const auto end = Clock::now();

            Require(checksum == expected, "Unexpected timing checksum");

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

    void Benchmark()
    {
        const auto source = benchmarks::MakeFoundationSource();

        const auto target = benchmarks::MakeFoundationTarget();

        const auto conversion = benchmarks::MakeFoundationConversion(source, target);

        const auto requirement = contracts::InformationRequirement::Create(
                                     "pairs", target, contracts::EInformationPresence::Required)
                                     .value();

        const auto signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("benchmark.foundation.dynamic").value(),
                    {1, 0, 0})
                    .value(),
                {requirement}, {requirement})
                .value();

        const auto protectedSignature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("benchmark.foundation.protected").value(),
                    {1, 0, 0})
                    .value(),
                {requirement}, {requirement})
                .value();

        constexpr contracts::SContractDeclarationCoverage Coverage{
            .Effects = contracts::EDeclarationCoverage::Complete,
            .Authority = contracts::EDeclarationCoverage::Complete};

        const auto declarations =
            contracts::ContractDeclarations::Create(signature.Descriptor(), {}, Coverage).value();

        const auto protectedDeclarations =
            contracts::ContractDeclarations::Create(
                protectedSignature.Descriptor(),
                {contracts::ContractProperty::Create(
                     information::ContractPropertyId::Parse("benchmark.foundation.effect").value(),
                     contracts::EContractPropertyKind::Effect)
                     .value(),
                 contracts::ContractProperty::Create(
                     information::ContractPropertyId::Parse("benchmark.foundation.authority")
                         .value(),
                     contracts::EContractPropertyKind::AuthorityRequirement)
                     .value()},
                Coverage)
                .value();

        const auto contract =
            contracts::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();

        const auto protectedContract =
            contracts::ContractView::Create(protectedSignature,
                                            {.Declarations = std::cref(protectedDeclarations)})
                .value();

        const auto kind = information::ContributionKindId::Parse("benchmark.behavior").value();

        const auto descriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("benchmark.foundation.native").value(),
                {1, 0, 0}, kind)
                .value();

        const auto protectedDescriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("benchmark.foundation.guarded").value(),
                {1, 0, 0}, kind)
                .value();

        const auto contribution =
            contributions::ContributionView::Create(descriptor, contract).value();

        const auto protectedContribution =
            contributions::ContributionView::Create(protectedDescriptor, protectedContract).value();

        contributions::ContributionCatalog catalog;

        Require(catalog.Register(contribution, contributions::EContributionAvailability::Available)
                    .has_value(),
                "Initial registration failed");

        const auto binding =
            contributions::ContributionBinding::Create(contract, contribution).value();

        const auto protectedBinding =
            contributions::ContributionBinding::Create(protectedContract, protectedContribution)
                .value();

        auto operation = benchmarks::MakeFoundationOperation(protectedDeclarations,
                                                             protectedDeclarations.Properties()[0])
                             .value();

        const auto& authorityRequirement = protectedDeclarations.Properties()[1];

        const auto root = authority::SControlledAuthority::Issue(operation, authorityRequirement,
                                                                 {.DelegationDepth = 1})
                              .value();

        const auto child = authority::SControlledAuthority::Delegate(root.Grant).value();

        const std::array scope{std::cref(child.Grant)};

        const std::array requirements{std::cref(authorityRequirement)};

        const std::array mappings{authority::SEffectBinding{operation, requirements}};

        const auto effects =
            authority::EffectBindings::Create(protectedContribution, mappings).value();

        const benchmarks::SFoundationState state{&target};

        const benchmarks::SFoundationState protectedState{&target, &operation};

        const auto endpoint =
            invocation::InvocationEndpoint::Create(contribution, benchmarks::ExecuteFoundation,
                                                   information::ValueView::Borrow(state))
                .value();

        const auto protectedEndpoint = invocation::ProtectedInvocationEndpoint::Create(
                                           effects, benchmarks::ExecuteProtectedFoundation,
                                           information::ValueView::Borrow(protectedState))
                                           .value();

        const SFoundationContext context{source,  target,   conversion,       catalog,
                                         binding, endpoint, protectedBinding, protectedEndpoint,
                                         scope};

        std::cout << "Benchmark cases: " << Cases.size() << '\n'
                  << "Scope entries: " << scope.size() << '\n'
                  << "Delegation edges: 1\n"
                  << "Units size: " << sizeof(benchmarks::SFoundationUnits) << '\n'
                  << "Pairs size: " << sizeof(benchmarks::SFoundationPairs) << '\n'
                  << "State size: " << sizeof(benchmarks::SFoundationState) << '\n'
                  << "Context size: " << sizeof(SFoundationContext) << '\n'
                  << "Binding size: " << sizeof(contributions::ContributionBinding) << '\n'
                  << "Endpoint size: " << sizeof(invocation::InvocationEndpoint) << '\n'
                  << "Protected endpoint size: " << sizeof(invocation::ProtectedInvocationEndpoint)
                  << '\n'
                  << "Outputs size: " << sizeof(invocation::InvocationOutputs) << '\n';

        for (const auto current : Cases)
        {
            Measure(current, context);
        }
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_DYNAMIC_FOUNDATION_ALLOCATION_BENCHMARK)
        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3);
#endif

        Benchmark();

        std::cout << "\nDynamic foundation benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Dynamic foundation benchmark failure: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
