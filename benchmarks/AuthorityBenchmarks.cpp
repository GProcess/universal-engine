#include "AuthorityBenchmarkOperations.hpp"

#if defined(UE_AUTHORITY_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <iomanip>
#include <ratio>
#endif

#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    namespace authority = ue::authority;
    namespace benchmarks = ue::benchmarks;
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using benchmarks::EAuthorityCase;
    using benchmarks::SAuthorityBenchmarkContext;

    struct SCase
    {
        EAuthorityCase Operation;
        std::string_view Name;
        bool Scalar;
        bool Heavy;
        bool AllocationFree;
    };

    constexpr std::array Cases{
        SCase{EAuthorityCase::NativeOwner, "Native owned target setup", false, true, false},
        SCase{EAuthorityCase::ProtectedOwner, "Protected association setup", false, true, false},
        SCase{EAuthorityCase::IssueGrant, "Issue held grant", false, false, true},
        SCase{EAuthorityCase::CheckGrant, "Check exact held grant", false, false, true},
        SCase{EAuthorityCase::PreflightOne, "Effect preflight scope 1", false, true, true},
        SCase{EAuthorityCase::PreflightMany, "Effect preflight scope 256", false, true, true},
        SCase{EAuthorityCase::NativeRead, "Direct native scalar", true, false, true},
        SCase{EAuthorityCase::NativeDenied, "Direct invalid target refusal", false, false, true},
        SCase{EAuthorityCase::InvokeOne, "Protected invocation scope 1", true, true, true},
        SCase{EAuthorityCase::InvokeMany, "Protected invocation scope 256", true, true, true},
        SCase{EAuthorityCase::InvokeMissing, "Protected invocation missing grant", false, true,
              true},
        SCase{EAuthorityCase::InvokeWrong, "Protected invocation wrong grant", false, true, true}};

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    std::uint64_t Expected(SCase current, std::size_t iteration) noexcept
    {
        return current.Scalar ? static_cast<std::uint64_t>(iteration % 1024) + 1 : 1;
    }

#if defined(UE_AUTHORITY_ALLOCATION_BENCHMARK)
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

    void Measure(SCase current, const SAuthorityBenchmarkContext& context)
    {
#if defined(UE_AUTHORITY_ALLOCATION_BENCHMARK)
        constexpr std::size_t iterations = 1'000;
#else
        const std::size_t iterations = current.Heavy ? 131'072 : 1'048'576;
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
                const auto value = benchmarks::RunAuthorityCase(current.Operation, context, i);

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

#if defined(UE_AUTHORITY_ALLOCATION_BENCHMARK)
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
                    "Unexpected allocation in repeated authority workload");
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

    authority::SControlledAuthority MakeDescendant(const authority::AuthorityGrant& root,
                                                   std::size_t depth)
    {
        Require(depth > 0 && depth <= authority::MaxAuthorityDelegationDepth,
                "Invalid benchmark delegation depth");

        std::optional<authority::SControlledAuthority> current;

        for (std::size_t edge = 1; edge <= depth; ++edge)
        {
            const auto& parent = current ? current->Grant : root;
            auto next = authority::SControlledAuthority::Delegate(
                parent, {.DelegationDepth = authority::MaxAuthorityDelegationDepth - edge});

            Require(next.has_value(), "Create benchmark descendant");
            current.emplace(std::move(*next));
        }

        return std::move(*current);
    }

    void MeasureDelegation(const SAuthorityBenchmarkContext& context)
    {
        using Clock = std::chrono::steady_clock;
        constexpr auto Maximum = authority::MaxAuthorityDelegationDepth;

        const auto root = authority::SControlledAuthority::Issue(
                              context.Operation, context.Requirement, {.DelegationDepth = Maximum})
                              .value();
        const auto child1 = MakeDescendant(root.Grant, 1);
        const auto child16 = MakeDescendant(root.Grant, 16);
        const auto parent63 = MakeDescendant(root.Grant, Maximum - 1);
        const auto child64 = MakeDescendant(root.Grant, Maximum);

        const auto finiteRoot =
            authority::SControlledAuthority::Issue(
                context.Operation, context.Requirement,
                {.DelegationDepth = Maximum, .ExpiresAt = Clock::time_point::max()})
                .value();
        const auto finite64 = MakeDescendant(finiteRoot.Grant, Maximum);

        auto revokedRoot = authority::SControlledAuthority::Issue(
                               context.Operation, context.Requirement, {.DelegationDepth = Maximum})
                               .value();
        const auto revoked64 = MakeDescendant(revokedRoot.Grant, Maximum);
        Require(revokedRoot.Revoker.Revoke().has_value(), "Revoke benchmark root");

        const auto expired =
            authority::SControlledAuthority::Issue(context.Operation, context.Requirement,
                                                   {.ExpiresAt = Clock::time_point::min()})
                .value();

        const std::array rootScope{std::cref(root.Grant)};
        const std::array depth1{std::cref(child1.Grant)};
        const std::array depth16{std::cref(child16.Grant)};
        const std::array depth63{std::cref(parent63.Grant)};
        const std::array depth64{std::cref(child64.Grant)};
        const std::array finiteScope{std::cref(finite64.Grant)};
        const std::array revokedRootScope{std::cref(revokedRoot.Grant)};
        const std::array revokedScope{std::cref(revoked64.Grant)};
        const std::array expiredScope{std::cref(expired.Grant)};

        std::vector<std::reference_wrapper<const authority::AuthorityGrant>> manyWrong(
            255, context.Wrong.front());
        manyWrong.push_back(std::cref(child64.Grant));

        std::vector<std::reference_wrapper<const authority::AuthorityGrant>> manyRevoked(
            15, std::cref(revoked64.Grant));
        manyRevoked.push_back(std::cref(child64.Grant));

        struct SScopedCase
        {
            SCase Case;
            authority::AuthorityScopeView Scope;
        };

        const std::array delegatedCases{
            SScopedCase{
                {EAuthorityCase::ControlledIssue, "Controlled root setup", false, true, false},
                rootScope},
            SScopedCase{
                {EAuthorityCase::DelegateGrant, "Delegate depth 1 setup", false, true, false},
                rootScope},
            SScopedCase{
                {EAuthorityCase::DelegateGrant, "Delegate depth 64 setup", false, true, false},
                depth63},
            SScopedCase{{EAuthorityCase::IssueAndRevoke, "Controlled setup and first revocation",
                         false, true, false},
                        rootScope},
            SScopedCase{{EAuthorityCase::RevokeGrant, "Repeated root revocation and check", false,
                         false, true},
                        revokedRootScope},
            SScopedCase{{EAuthorityCase::Applicable, "Direct applicability", false, false, true},
                        context.One},
            SScopedCase{{EAuthorityCase::Applicable, "Controlled applicability depth 0", false,
                         false, true},
                        rootScope},
            SScopedCase{
                {EAuthorityCase::Applicable, "Delegated applicability depth 1", false, false, true},
                depth1},
            SScopedCase{
                {EAuthorityCase::Applicable, "Delegated applicability depth 16", false, true, true},
                depth16},
            SScopedCase{
                {EAuthorityCase::Applicable, "Delegated applicability depth 64", false, true, true},
                depth64},
            SScopedCase{
                {EAuthorityCase::Applicable, "Finite applicability depth 64", false, true, true},
                finiteScope},
            SScopedCase{{EAuthorityCase::Inapplicable, "Revoked ancestor refusal depth 64", false,
                         true, true},
                        revokedScope},
            SScopedCase{{EAuthorityCase::Inapplicable, "Expired root applicability refusal", false,
                         false, true},
                        expiredScope},
            SScopedCase{{EAuthorityCase::CheckGrant, "Check authority depth 64", false, true, true},
                        depth64},
            SScopedCase{{EAuthorityCase::PreflightOne, "Delegated preflight depth 64 scope 1",
                         false, true, true},
                        depth64},
            SScopedCase{{EAuthorityCase::PreflightMany, "Delegated preflight depth 64 scope 256",
                         false, true, true},
                        manyWrong},
            SScopedCase{
                {EAuthorityCase::InvokeOne, "Controlled invocation depth 0", true, true, true},
                rootScope},
            SScopedCase{
                {EAuthorityCase::InvokeOne, "Delegated invocation depth 1", true, true, true},
                depth1},
            SScopedCase{
                {EAuthorityCase::InvokeOne, "Delegated invocation depth 16", true, true, true},
                depth16},
            SScopedCase{
                {EAuthorityCase::InvokeOne, "Delegated invocation depth 64", true, true, true},
                depth64},
            SScopedCase{{EAuthorityCase::InvokeOne, "Finite invocation depth 64", true, true, true},
                        finiteScope},
            SScopedCase{{EAuthorityCase::InvokeWrong, "Invocation revoked ancestor depth 64", false,
                         true, true},
                        revokedScope},
            SScopedCase{{EAuthorityCase::InvokeWrong, "Invocation expired root", false, true, true},
                        expiredScope},
            SScopedCase{{EAuthorityCase::InvokeMany, "Delegated invocation depth 64 scope 256",
                         true, true, true},
                        manyWrong},
            SScopedCase{{EAuthorityCase::InvokeMany,
                         "Delegated invocation depth 64 revoked scope 16", true, true, true},
                        manyRevoked}};

        std::cout << "\nDelegation benchmark cases: " << delegatedCases.size() << '\n'
                  << "Maximum delegation depth: " << Maximum << '\n'
                  << "Delegated scope entries: " << depth64.size() << " / " << manyWrong.size()
                  << " / " << manyRevoked.size() << '\n';

        auto scopedContext = context;
        scopedContext.Revoker = &revokedRoot.Revoker;

        for (const auto& entry : delegatedCases)
        {
            scopedContext.One = entry.Scope;
            scopedContext.Many = entry.Scope;
            scopedContext.Wrong = entry.Scope;
            Measure(entry.Case, scopedContext);
        }
    }

    void Benchmark()
    {
        const auto signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("benchmark.authority").value(), {1, 0, 0})
                    .value(),
                {}, {})
                .value();

        const auto declarations =
            contracts::ContractDeclarations::Create(
                signature.Descriptor(),
                {contracts::ContractProperty::Create(
                     information::ContractPropertyId::Parse("benchmark.effect.scalar").value(),
                     contracts::EContractPropertyKind::Effect)
                     .value(),
                 contracts::ContractProperty::Create(
                     information::ContractPropertyId::Parse("benchmark.authority.scalar").value(),
                     contracts::EContractPropertyKind::AuthorityRequirement)
                     .value()},
                {.Effects = contracts::EDeclarationCoverage::Complete,
                 .Authority = contracts::EDeclarationCoverage::Complete})
                .value();

        const auto contract =
            contracts::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();

        const auto descriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("benchmark.authority.native").value(), {1, 0, 0},
                information::ContributionKindId::Parse("benchmark.native").value())
                .value();

        const auto contribution =
            contributions::ContributionView::Create(descriptor, contract).value();
        const auto binding =
            contributions::ContributionBinding::Create(contract, contribution).value();

        const auto& effect = declarations.Properties()[0];
        const auto& requirement = declarations.Properties()[1];

        auto operation = benchmarks::MakeAuthorityOperation(declarations, effect).value();
        const auto otherOperation =
            benchmarks::MakeAuthorityOperation(declarations, effect).value();
        const auto grant = authority::AuthorityGrant::Issue(operation, requirement).value();
        const auto wrongGrant =
            authority::AuthorityGrant::Issue(otherOperation, requirement).value();

        const std::array one{std::cref(grant)};
        const std::array wrong{std::cref(wrongGrant)};
        std::vector<std::reference_wrapper<const authority::AuthorityGrant>> many(
            255, std::cref(wrongGrant));
        many.push_back(std::cref(grant));

        const std::array requirements{std::cref(requirement)};
        const std::array bindings{authority::SEffectBinding{operation, requirements}};
        const auto effects = authority::EffectBindings::Create(contribution, bindings).value();

        benchmarks::SAuthorityTarget nativeTarget;
        benchmarks::SAuthorityWork work{&operation};
        auto* workPointer = &work;
        const auto endpoint = invocation::ProtectedInvocationEndpoint::Create(
                                  effects, benchmarks::ExecuteProtectedScalar,
                                  information::ValueView::Borrow(workPointer))
                                  .value();

        const SAuthorityBenchmarkContext context{declarations, effect,  requirement,  operation,
                                                 effects,      binding, endpoint,     one,
                                                 many,         wrong,   nativeTarget, work};

        std::cout << "Scope entries: " << one.size() << " / " << many.size() << '\n'
                  << "Benchmark cases: " << Cases.size() << '\n'
                  << "Owned target bytes: " << sizeof(benchmarks::SAuthorityTarget) << '\n';

        for (const auto current : Cases)
        {
            Measure(current, context);
        }

        MeasureDelegation(context);
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_AUTHORITY_ALLOCATION_BENCHMARK)
        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3);
#endif
        Benchmark();
        std::cout << "\nAuthority benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Authority benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
