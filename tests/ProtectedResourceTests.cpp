#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/EffectBindings.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationOutputs.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <functional>
#include <iostream>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
    namespace authority = ue::authority;
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    constexpr std::size_t UnchangedCount = 99;

    struct SReadProbe
    {
        char Byte = '#';
        std::size_t Count = UnchangedCount;
        unsigned int Calls = 0;

        void Reset() noexcept
        {
            Byte = '#';
            Count = UnchangedCount;
        }
    };

    struct SNestedRead
    {
        const contributions::ContributionBinding* Binding;
        const invocation::ProtectedInvocationEndpoint* Endpoint;
        authority::AuthorityScopeView Scope;
    };

    struct SReadState
    {
        const authority::ProtectedOperation* Operation;
        SReadProbe* Probe;
        const SNestedRead* Nested = nullptr;
    };

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool Unchanged(const SReadProbe& probe, unsigned int calls)
    {
        return probe.Byte == '#' && probe.Count == UnchangedCount && probe.Calls == calls;
    }

    bool ReadSucceeded(const invocation::InvocationResult& result, const SReadProbe& probe,
                       char expected, unsigned int calls)
    {
        return result && result->Arguments().empty() && probe.Byte == expected &&
               probe.Count == 1 && probe.Calls == calls;
    }

    bool Failed(const invocation::InvocationResult& result, invocation::EInvocationPhase phase,
                std::errc error)
    {
        return !result && result.error().Phase == phase &&
               result.error().Error == std::make_error_code(error) &&
               result.error().BehaviorCalled() ==
                   (phase == invocation::EInvocationPhase::Execution);
    }

    ue::TResult<void> CheckFile(const authority::FileReadAccess& file)
    {
        if (!file.IsValid())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    ue::TResult<void> ReadFile(authority::FileReadAccess& file, const std::span<char>& destination,
                               std::size_t& count)
    {
        const auto read = file.Read(destination);

        if (!read)
        {
            return std::unexpected(read.error());
        }

        count = *read;
        return {};
    }

    ue::TResult<void> Admit(const contributions::ContributionBinding& binding,
                            const invocation::ProtectedInvocationEndpoint& endpoint,
                            contracts::ArgumentSequenceView inputs, authority::AuthorityScopeView,
                            contracts::SArgumentValidationPolicy)
    {
        if (!inputs.empty() || endpoint.State().TryGet<SReadState>() == nullptr ||
            &binding.Contribution().Descriptor() != &endpoint.Effects().Contribution().Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    constexpr invocation::SProtectedInvocationPolicy Policy{.Admit = Admit};

    ue::TResult<void> Read(information::ValueView value, contracts::ArgumentSequenceView,
                           invocation::ProtectedEffectAccess& access,
                           invocation::InvocationOutputWriter&)
    {
        const auto* state = value.TryGet<SReadState>();

        if (state == nullptr || state->Operation == nullptr || state->Probe == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        auto& probe = *state->Probe;
        ++probe.Calls;

        // Only an explicitly supplied borrow is forwarded. No ambient authority.
        if (state->Nested != nullptr)
        {
            const auto& nested = *state->Nested;
            const auto result = invocation::InvokeProtected(*nested.Binding, *nested.Endpoint, {},
                                                            nested.Scope, Policy);

            if (!result)
            {
                return std::unexpected(result.error().Error);
            }
        }

        const std::span<char> destination{&probe.Byte, 1};

        return access.Perform(*state->Operation, information::ValueView::Borrow(destination),
                              information::MutableValueView::Borrow(probe.Count));
    }

    bool TestResources(const std::filesystem::path& pathA, const std::filesystem::path& pathB)
    {
        const auto signature = contracts::ContractSignature::Create(
            contracts::ContractDescriptor::Create(
                information::ContractId::Parse("test.protected.read").value(), {1, 0, 0})
                .value(),
            {}, {});

        if (!Check(signature.has_value(), "Create read signature"))
        {
            return false;
        }

        const auto declarations = contracts::ContractDeclarations::Create(
            signature->Descriptor(),
            {contracts::ContractProperty::Create(
                 information::ContractPropertyId::Parse("test.effect.read").value(),
                 contracts::EContractPropertyKind::Effect)
                 .value(),
             contracts::ContractProperty::Create(
                 information::ContractPropertyId::Parse("test.authority.read").value(),
                 contracts::EContractPropertyKind::AuthorityRequirement)
                 .value()},
            {.Effects = contracts::EDeclarationCoverage::Complete,
             .Authority = contracts::EDeclarationCoverage::Complete});

        if (!Check(declarations.has_value(), "Create complete declarations"))
        {
            return false;
        }

        const auto contract =
            contracts::ContractView::Create(*signature, {.Declarations = std::cref(*declarations)});
        const auto descriptorA = contributions::ContributionDescriptor::Create(
            information::ContributionId::Parse("test.protected.read_a").value(), {1, 0, 0},
            information::ContributionKindId::Parse("test.native").value());
        const auto descriptorB = contributions::ContributionDescriptor::Create(
            information::ContributionId::Parse("test.protected.read_b").value(), {1, 0, 0},
            information::ContributionKindId::Parse("test.native").value());

        if (!Check(contract && descriptorA && descriptorB, "Create independent definitions"))
        {
            return false;
        }

        const auto contributionA = contributions::ContributionView::Create(*descriptorA, *contract);
        const auto contributionB = contributions::ContributionView::Create(*descriptorB, *contract);

        contributions::ContributionCatalog catalog;

        if (!Check(contributionA && contributionB &&
                       catalog.Register(*contributionA,
                                        contributions::EContributionAvailability::Available) &&
                       catalog.Register(*contributionB,
                                        contributions::EContributionAvailability::Available),
                   "Register both contributions"))
        {
            return false;
        }

        const auto resolvedA = contributions::ResolveExplicit(catalog.Entries(), descriptorA->Id(),
                                                              {1, 0, 0}, {*contract});
        const auto resolvedB = contributions::ResolveExplicit(catalog.Entries(), descriptorB->Id(),
                                                              {1, 0, 0}, {*contract});

        if (!Check(resolvedA && resolvedB, "Resolve both contributions"))
        {
            return false;
        }

        const auto bindingA =
            contributions::ContributionBinding::Create(*contract, resolvedA->Contribution);
        const auto bindingB =
            contributions::ContributionBinding::Create(*contract, resolvedB->Contribution);

        auto fileA = authority::GrantFileRead(pathA);
        auto fileB = authority::GrantFileRead(pathB);
        auto closedFile = authority::GrantFileRead(pathA);

        if (!Check(bindingA && bindingB && fileA && fileB && closedFile,
                   "Bind contributions and acquire real resources") ||
            !Check(closedFile->Close().has_value(), "Close separate acquired resource"))
        {
            return false;
        }

        const auto& effect = declarations->Properties()[0];
        const auto& requirement = declarations->Properties()[1];

        const auto makeOperation = [&](authority::FileReadAccess file)
        {
            return authority::ProtectedOperation::Create<authority::FileReadAccess, std::span<char>,
                                                         std::size_t, CheckFile, ReadFile>(
                *declarations, effect,
                information::Value::Make<authority::FileReadAccess>(std::move(file)));
        };

        // 1. An invalid held native resource cannot establish a protected association.
        const auto invalid = makeOperation(std::move(*closedFile));

        if (!Check(!invalid && invalid.error() == std::errc::permission_denied,
                   "Closed native access is rejected"))
        {
            return false;
        }

        auto operationA = makeOperation(std::move(*fileA));
        auto operationB = makeOperation(std::move(*fileB));

        if (!Check(operationA && operationB, "Create independent protected associations"))
        {
            return false;
        }

        auto grantA = authority::AuthorityGrant::Issue(*operationA, requirement);
        auto grantB = authority::AuthorityGrant::Issue(*operationB, requirement);

        if (!Check(grantA && grantB, "Issue exact grants"))
        {
            return false;
        }

        const std::array scopeA{std::cref(*grantA)};
        const std::array scopeB{std::cref(*grantB)};
        const std::array bothScopes{std::cref(*grantA), std::cref(*grantB)};
        const std::array requirements{std::cref(requirement)};
        const std::array mappingsA{authority::SEffectBinding{*operationA, requirements}};
        const std::array mappingsB{authority::SEffectBinding{*operationB, requirements}};

        const auto effectsA = authority::EffectBindings::Create(*contributionA, mappingsA);
        const auto effectsB = authority::EffectBindings::Create(*contributionB, mappingsB);

        if (!Check(effectsA && effectsB, "Create exact effect mappings"))
        {
            return false;
        }

        SReadProbe probeA;
        SReadProbe probeB;
        SReadState stateA{&*operationA, &probeA};
        const SReadState stateB{&*operationB, &probeB};

        const auto endpointA = invocation::ProtectedInvocationEndpoint::Create(
            *effectsA, Read, information::ValueView::Borrow(stateA));
        const auto endpointB = invocation::ProtectedInvocationEndpoint::Create(
            *effectsB, Read, information::ValueView::Borrow(stateB));

        if (!Check(endpointA && endpointB, "Create protected endpoints"))
        {
            return false;
        }

        using enum invocation::EInvocationPhase;

        // 2. Resolution and binding do not provide authority.
        const auto absent = invocation::InvokeProtected(*bindingB, *endpointB, {}, {}, Policy);
        const auto wrong = invocation::InvokeProtected(*bindingB, *endpointB, {}, scopeA, Policy);

        if (!Check(Failed(absent, Admission, std::errc::permission_denied) &&
                       Failed(wrong, Admission, std::errc::permission_denied) &&
                       Unchanged(probeA, 0) && Unchanged(probeB, 0),
                   "Empty and wrong scopes deny before business execution"))
        {
            return false;
        }

        // 3. Even both grants do not establish an incorrect endpoint association.
        const auto wrongBinding =
            invocation::InvokeProtected(*bindingB, *endpointA, {}, bothScopes, Policy);

        if (!Check(Failed(wrongBinding, Admission, std::errc::operation_not_supported) &&
                       Unchanged(probeA, 0) && Unchanged(probeB, 0),
                   "Wrong endpoint association is denied"))
        {
            return false;
        }

        // 4. A grant for B cannot expand A's declared effect mapping.
        stateA.Operation = &*operationB;
        const auto foreign =
            invocation::InvokeProtected(*bindingA, *endpointA, {}, bothScopes, Policy);
        stateA.Operation = &*operationA;

        if (!Check(Failed(foreign, Execution, std::errc::operation_not_supported) &&
                       Unchanged(probeA, 1) && Unchanged(probeB, 0),
                   "Undeclared effect is denied at use"))
        {
            return false;
        }

        // 5. Both files still start at their first byte.
        const auto firstA = invocation::InvokeProtected(*bindingA, *endpointA, {}, scopeA, Policy);
        const auto firstB = invocation::InvokeProtected(*bindingB, *endpointB, {}, scopeB, Policy);

        if (!Check(ReadSucceeded(firstA, probeA, 'U', 2) && ReadSucceeded(firstB, probeB, 'R', 1),
                   "Independent reads prove earlier denials did not consume bytes"))
        {
            return false;
        }

        probeA.Reset();
        probeB.Reset();

        // 6. Outer scope contains both grants, but no authority propagates automatically.
        SNestedRead nested{&*bindingB, &*endpointB, {}};
        stateA.Nested = &nested;

        const auto absentNested =
            invocation::InvokeProtected(*bindingA, *endpointA, {}, bothScopes, Policy);

        if (!Check(Failed(absentNested, Execution, std::errc::permission_denied) &&
                       Unchanged(probeA, 3) && Unchanged(probeB, 1),
                   "Nested invocation without explicit scope is denied"))
        {
            return false;
        }

        // 7. A separately supplied borrow allows the nested call.
        nested.Scope = scopeB;
        const auto composed =
            invocation::InvokeProtected(*bindingA, *endpointA, {}, scopeA, Policy);
        stateA.Nested = nullptr;

        if (!Check(ReadSucceeded(composed, probeA, 'n', 4) && probeB.Byte == 'e' &&
                       probeB.Count == 1 && probeB.Calls == 2,
                   "Explicit composition reads the next byte of both files"))
        {
            return false;
        }

        probeA.Reset();
        probeB.Reset();

        const auto nextA = invocation::InvokeProtected(*bindingA, *endpointA, {}, scopeA, Policy);
        const auto nextB = invocation::InvokeProtected(*bindingB, *endpointB, {}, scopeB, Policy);

        if (!Check(ReadSucceeded(nextA, probeA, 'i', 5) && ReadSucceeded(nextB, probeB, 'p', 3),
                   "Repeated independent invocation preserves resource positions"))
        {
            return false;
        }

        // 8. A borrowed scope does not retain authority after its holder is moved from.
        probeB.Reset();
        const auto transferred = std::move(*grantB);
        const auto movedFrom =
            invocation::InvokeProtected(*bindingB, *endpointB, {}, scopeB, Policy);

        if (!Check(!grantB->HasValue() &&
                       Failed(movedFrom, Admission, std::errc::permission_denied) &&
                       Unchanged(probeB, 3),
                   "Moved-from grant is denied"))
        {
            return false;
        }

        const std::array transferredScope{std::cref(transferred)};
        const auto transferredRead =
            invocation::InvokeProtected(*bindingB, *endpointB, {}, transferredScope, Policy);

        return Check(ReadSucceeded(transferredRead, probeB, 'l', 4),
                     "Transferred grant can consume the unchanged next byte");
    }
} // namespace

int main(int argc, char* argv[])
{
    if (argc != 3)
    {
        std::cerr << "Expected two protected resource fixture paths.\n";
        return EXIT_FAILURE;
    }

    if (!TestResources(std::filesystem::path{argv[1]}, std::filesystem::path{argv[2]}))
    {
        return EXIT_FAILURE;
    }

    std::cout << "All protected resource tests passed.\n";
    return EXIT_SUCCESS;
}
