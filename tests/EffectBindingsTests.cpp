#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/EffectBindings.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    namespace authority = ue::authority;
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using authority::AuthorityGrant;
    using authority::EffectBindings;
    using authority::ProtectedOperation;
    using authority::SEffectBinding;

    static_assert(!std::is_default_constructible_v<EffectBindings>);
    static_assert(std::is_nothrow_copy_constructible_v<EffectBindings>);
    static_assert(std::is_nothrow_move_constructible_v<EffectBindings>);
    static_assert(!std::is_copy_assignable_v<EffectBindings>);
    static_assert(!std::is_move_assignable_v<EffectBindings>);

    constexpr contracts::SContractDeclarationCoverage CompleteCoverage{
        .Effects = contracts::EDeclarationCoverage::Complete,
        .Authority = contracts::EDeclarationCoverage::Complete};

    struct SProbe
    {
        bool Valid = true;
        unsigned int Checks = 0;
        unsigned int Calls = 0;
        authority::AuthorityRevoker* RevokeOnCheck = nullptr;
        unsigned int RevokeAtCheck = 0;
    };

    struct STarget
    {
        SProbe* Probe;
    };

    ue::TResult<void> Observe(const STarget& target)
    {
        ++target.Probe->Checks;

        if (target.Probe->RevokeOnCheck != nullptr &&
            target.Probe->Checks == target.Probe->RevokeAtCheck)
        {
            if (const auto revoked = target.Probe->RevokeOnCheck->Revoke(); !revoked)
            {
                return revoked;
            }
        }

        if (!target.Probe->Valid)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    ue::TResult<void> Execute(STarget& target, const int& request, int& response)
    {
        ++target.Probe->Calls;
        response = request;
        return {};
    }

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    bool HasError(const ue::TResult<ValueType>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    contracts::ContractProperty Property(std::string_view id, contracts::EContractPropertyKind kind)
    {
        return contracts::ContractProperty::Create(
                   information::ContractPropertyId::Parse(id).value(), kind)
            .value();
    }

    contracts::ContractDeclarations
    MakeDeclarations(const contracts::ContractSignature& signature,
                     contracts::SContractDeclarationCoverage coverage)
    {
        return contracts::ContractDeclarations::Create(
                   signature.Descriptor(),
                   {Property("test.effect.first", contracts::EContractPropertyKind::Effect),
                    Property("test.effect.second", contracts::EContractPropertyKind::Effect),
                    Property("test.authority.read",
                             contracts::EContractPropertyKind::AuthorityRequirement),
                    Property("test.authority.first",
                             contracts::EContractPropertyKind::AuthorityRequirement),
                    Property("test.authority.second",
                             contracts::EContractPropertyKind::AuthorityRequirement),
                    Property("test.guarantee", contracts::EContractPropertyKind::Guarantee)},
                   coverage)
            .value();
    }

    ProtectedOperation MakeOperation(const contracts::ContractDeclarations& declarations,
                                     const contracts::ContractProperty& effect, SProbe& probe)
    {
        return ProtectedOperation::Create<STarget, int, int, Observe, Execute>(
                   declarations, effect, information::Value::Make<STarget>(&probe))
            .value();
    }

    struct SFixture
    {
        explicit SFixture(contracts::SContractDeclarationCoverage coverage = CompleteCoverage)
            : Declarations(MakeDeclarations(Signature, coverage))
        {
        }

        contracts::ContractSignature Signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("test.effects").value(), {1, 0, 0})
                    .value(),
                {}, {})
                .value();

        contracts::ContractDeclarations Declarations;

        contracts::ContractView Contract =
            contracts::ContractView::Create(Signature, {.Declarations = std::cref(Declarations)})
                .value();

        contributions::ContributionDescriptor Descriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("test.effects.native").value(), {1, 0, 0},
                information::ContributionKindId::Parse("test.behavior").value())
                .value();

        contributions::ContributionView Contribution =
            contributions::ContributionView::Create(Descriptor, Contract).value();

        contributions::ContributionBinding Binding =
            contributions::ContributionBinding::Create(Contract, Contribution).value();

        SProbe FirstProbe;
        SProbe SecondProbe;

        ProtectedOperation First = MakeOperation(Declarations, PropertyAt(0), FirstProbe);
        ProtectedOperation Second = MakeOperation(Declarations, PropertyAt(1), SecondProbe);

        std::array<std::reference_wrapper<const contracts::ContractProperty>, 2> FirstRequirements{
            std::cref(PropertyAt(2)), std::cref(PropertyAt(3))};

        std::array<std::reference_wrapper<const contracts::ContractProperty>, 2> SecondRequirements{
            std::cref(PropertyAt(2)), std::cref(PropertyAt(4))};

        std::array<SEffectBinding, 2> Bindings{SEffectBinding{First, FirstRequirements},
                                               SEffectBinding{Second, SecondRequirements}};

        const contracts::ContractProperty& PropertyAt(std::size_t index) const
        {
            return Declarations.Properties()[index];
        }
    };

    struct SGrants
    {
        explicit SGrants(const SFixture& fixture)
            : FirstRead(AuthorityGrant::Issue(fixture.First, fixture.PropertyAt(2)).value()),
              FirstSpecific(AuthorityGrant::Issue(fixture.First, fixture.PropertyAt(3)).value()),
              SecondRead(AuthorityGrant::Issue(fixture.Second, fixture.PropertyAt(2)).value()),
              SecondSpecific(AuthorityGrant::Issue(fixture.Second, fixture.PropertyAt(4)).value())
        {
        }

        AuthorityGrant FirstRead;
        AuthorityGrant FirstSpecific;
        AuthorityGrant SecondRead;
        AuthorityGrant SecondSpecific;

        std::array<std::reference_wrapper<const AuthorityGrant>, 4> Scope{
            std::cref(FirstRead), std::cref(FirstSpecific), std::cref(SecondRead),
            std::cref(SecondSpecific)};
    };

    bool TestCompleteMapping()
    {
        SFixture fixture;
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings);

        if (!Check(mapping && mapping->CheckBinding(fixture.Binding) &&
                       &mapping->Contribution().Descriptor() == &fixture.Descriptor &&
                       mapping->Bindings().data() == fixture.Bindings.data(),
                   "Complete exact mapping is checked and borrowed"))
        {
            return false;
        }

        const auto copy = *mapping;

        return Check(copy.CheckAssociations() && fixture.FirstProbe.Checks == 1 &&
                         fixture.SecondProbe.Checks == 1 && fixture.FirstProbe.Calls == 0 &&
                         fixture.SecondProbe.Calls == 0,
                     "Structural checks do not observe or execute targets");
    }

    bool TestCoverage()
    {
        SFixture fixture;
        SFixture partial({.Effects = contracts::EDeclarationCoverage::Partial,
                          .Authority = contracts::EDeclarationCoverage::Complete});
        SFixture partialAuthority({.Effects = contracts::EDeclarationCoverage::Complete,
                                   .Authority = contracts::EDeclarationCoverage::Partial});
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);
        const auto contract = contracts::ContractView::Create(fixture.Signature).value();
        const auto noDeclarations =
            contributions::ContributionView::Create(fixture.Descriptor, contract).value();
        const auto metadata = contributions::ContributionView::Create(fixture.Descriptor).value();

        const auto emptyDeclarations = contracts::ContractDeclarations::Create(
                                           fixture.Signature.Descriptor(), {}, CompleteCoverage)
                                           .value();
        const auto emptyContract =
            contracts::ContractView::Create(fixture.Signature,
                                            {.Declarations = std::cref(emptyDeclarations)})
                .value();
        const auto emptyContribution =
            contributions::ContributionView::Create(fixture.Descriptor, emptyContract).value();

        return Check(
            HasError(EffectBindings::Create(partial.Contribution, partial.Bindings), unsupported) &&
                HasError(EffectBindings::Create(partialAuthority.Contribution,
                                                partialAuthority.Bindings),
                         unsupported) &&
                HasError(EffectBindings::Create(noDeclarations, fixture.Bindings), unsupported) &&
                HasError(EffectBindings::Create(metadata, fixture.Bindings), unsupported) &&
                HasError(EffectBindings::Create(emptyContribution, {}), unsupported),
            "Missing or partial coverage and the empty protected path are refused");
    }

    bool TestMissingMappings()
    {
        SFixture fixture;
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);
        const std::array oneEffect{fixture.Bindings[0]};
        const std::array commonOnly{std::cref(fixture.PropertyAt(2))};
        const std::array missingRequirement{SEffectBinding{fixture.First, commonOnly},
                                            fixture.Bindings[1]};
        const std::array noRequirements{SEffectBinding{fixture.First, {}}, fixture.Bindings[1]};

        return Check(
            HasError(EffectBindings::Create(fixture.Contribution, {}), unsupported) &&
                HasError(EffectBindings::Create(fixture.Contribution, oneEffect), unsupported) &&
                HasError(EffectBindings::Create(fixture.Contribution, missingRequirement),
                         unsupported) &&
                HasError(EffectBindings::Create(fixture.Contribution, noRequirements), unsupported),
            "Every effect and authority requirement must be accounted for");
    }

    bool TestDuplicateMappings()
    {
        SFixture fixture;
        SProbe otherProbe;
        auto other = MakeOperation(fixture.Declarations, fixture.PropertyAt(0), otherProbe);
        const std::array duplicateEffect{fixture.Bindings[0], fixture.Bindings[1],
                                         SEffectBinding{other, fixture.FirstRequirements}};

        const std::array duplicateRequirement{std::cref(fixture.PropertyAt(2)),
                                              std::cref(fixture.PropertyAt(3)),
                                              std::cref(fixture.PropertyAt(3))};
        const std::array duplicateRequirements{SEffectBinding{fixture.First, duplicateRequirement},
                                               fixture.Bindings[1]};

        return Check(
            HasError(EffectBindings::Create(fixture.Contribution, duplicateEffect),
                     ue::make_error_code(ue::EErrorCode::Ambiguous)) &&
                HasError(EffectBindings::Create(fixture.Contribution, duplicateRequirements),
                         std::make_error_code(std::errc::invalid_argument)),
            "Duplicate effects and repeated requirements are refused");
    }

    bool TestForeignAssociations()
    {
        SFixture fixture;
        SFixture foreign;
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        const auto copiedRequirement = fixture.PropertyAt(3);

        const std::array wrongOperation{foreign.Bindings[0], fixture.Bindings[1]};
        const std::array foreignRequirements{std::cref(fixture.PropertyAt(2)),
                                             std::cref(foreign.PropertyAt(3))};
        const std::array copiedRequirements{std::cref(fixture.PropertyAt(2)),
                                            std::cref(copiedRequirement)};
        const std::array wrongKind{std::cref(fixture.PropertyAt(2)),
                                   std::cref(fixture.PropertyAt(5))};
        const std::array foreignBinding{SEffectBinding{fixture.First, foreignRequirements},
                                        fixture.Bindings[1]};
        const std::array copiedBinding{SEffectBinding{fixture.First, copiedRequirements},
                                       fixture.Bindings[1]};
        const std::array wrongKindBinding{SEffectBinding{fixture.First, wrongKind},
                                          fixture.Bindings[1]};

        return Check(
            HasError(EffectBindings::Create(fixture.Contribution, wrongOperation), unsupported) &&
                HasError(EffectBindings::Create(fixture.Contribution, foreignBinding), invalid) &&
                HasError(EffectBindings::Create(fixture.Contribution, copiedBinding), invalid) &&
                HasError(EffectBindings::Create(fixture.Contribution, wrongKindBinding), invalid),
            "Equal identifiers and foreign declarations cannot substitute associations");
    }

    bool TestExactBinding()
    {
        SFixture fixture;
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();
        const auto copiedDescriptor = fixture.Descriptor;
        const auto copiedContribution =
            contributions::ContributionView::Create(copiedDescriptor, fixture.Contract).value();
        const auto copiedBinding =
            contributions::ContributionBinding::Create(fixture.Contract, copiedContribution)
                .value();

        const auto alternateSignature = fixture.Signature;
        const auto alternateDeclarations = MakeDeclarations(alternateSignature, CompleteCoverage);
        const auto alternateContract =
            contracts::ContractView::Create(alternateSignature,
                                            {.Declarations = std::cref(alternateDeclarations)})
                .value();
        const auto alternateContribution =
            contributions::ContributionView::Create(fixture.Descriptor, alternateContract).value();
        const auto alternateBinding =
            contributions::ContributionBinding::Create(alternateContract, alternateContribution)
                .value();

        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(mapping.CheckBinding(fixture.Binding) &&
                         HasError(mapping.CheckBinding(copiedBinding), unsupported) &&
                         HasError(mapping.CheckBinding(alternateBinding), unsupported),
                     "Exact contribution and contract associations are required");
    }

    bool TestAllOfPreflight()
    {
        SFixture fixture;
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();
        SGrants grants(fixture);
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const std::array duplicateGrant{std::cref(grants.FirstRead), std::cref(grants.FirstRead),
                                        std::cref(grants.SecondRead),
                                        std::cref(grants.SecondSpecific)};

        if (!Check(HasError(mapping.CheckAuthority({}), denied) &&
                       HasError(mapping.CheckAuthority(duplicateGrant), denied) &&
                       HasError(mapping.CheckAuthority(
                                    authority::AuthorityScopeView{grants.Scope}.first(3)),
                                denied) &&
                       fixture.FirstProbe.Checks == 3 && fixture.SecondProbe.Checks == 3,
                   "Missing any exact grant denies before observing either target"))
        {
            return false;
        }

        return Check(mapping.CheckAuthority(grants.Scope) && fixture.FirstProbe.Checks == 4 &&
                         fixture.SecondProbe.Checks == 4 && fixture.FirstProbe.Calls == 0 &&
                         fixture.SecondProbe.Calls == 0,
                     "All requirements for both operations are conjunctive");
    }

    bool TestCurrentEffectCheck()
    {
        SFixture fixture;
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();
        SGrants grants(fixture);
        SProbe foreignProbe;
        auto foreign = MakeOperation(fixture.Declarations, fixture.PropertyAt(0), foreignProbe);
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto firstScope = authority::AuthorityScopeView{grants.Scope}.first(2);

        if (!Check(mapping.CheckEffectAuthority(fixture.First, firstScope) &&
                       HasError(mapping.CheckEffectAuthority(fixture.Second, firstScope), denied) &&
                       HasError(mapping.CheckEffectAuthority(foreign, grants.Scope),
                                std::make_error_code(std::errc::operation_not_supported)) &&
                       fixture.FirstProbe.Checks == 4 && fixture.SecondProbe.Checks == 3 &&
                       foreignProbe.Checks == 1,
                   "Only the exact mapped operation can be checked with its own grants"))
        {
            return false;
        }

        const auto moved = std::move(grants.FirstSpecific);

        return Check(
            moved.HasValue() &&
                HasError(mapping.CheckEffectAuthority(fixture.First, firstScope), denied) &&
                HasError(mapping.CheckAuthority(grants.Scope), denied) &&
                fixture.FirstProbe.Checks == 4 && fixture.SecondProbe.Checks == 3,
            "Subsequent checks do not reuse earlier grant satisfaction");
    }

    bool TestLiveTargets()
    {
        SFixture fixture;
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();
        const SGrants grants(fixture);
        fixture.SecondProbe.Valid = false;
        const auto denied = std::make_error_code(std::errc::permission_denied);

        if (!Check(HasError(mapping.CheckAuthority(grants.Scope), denied) &&
                       fixture.FirstProbe.Checks == 4 && fixture.SecondProbe.Checks == 4,
                   "All held grants do not override invalid target state"))
        {
            return false;
        }

        fixture.SecondProbe.Valid = true;

        return Check(mapping.CheckAuthority(grants.Scope) && fixture.FirstProbe.Checks == 5 &&
                         fixture.SecondProbe.Checks == 5 && fixture.FirstProbe.Calls == 0 &&
                         fixture.SecondProbe.Calls == 0,
                     "Every preflight observes current target state without executing effects");
    }

    bool TestLiveAssociations()
    {
        SFixture fixture;
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();
        const SGrants grants(fixture);
        const auto moved = std::move(fixture.Second);

        return Check(moved.CheckAssociations() &&
                         HasError(mapping.CheckAssociations(),
                                  ue::make_error_code(ue::EErrorCode::InvalidState)) &&
                         HasError(mapping.CheckAuthority(grants.Scope),
                                  ue::make_error_code(ue::EErrorCode::InvalidState)) &&
                         fixture.FirstProbe.Checks == 3 && fixture.SecondProbe.Checks == 3,
                     "Invalidated live operation is refused before any target observation");
    }

    struct SAuditState
    {
        SFixture* Fixture;
        bool InvalidateSecond = false;
        unsigned int Calls = 0;
        int FirstResponse = -1;
        int SecondResponse = -1;
        bool Sticky = false;
    };

    ue::TResult<void> AuditExecute(information::ValueView value, contracts::ArgumentSequenceView,
                                   invocation::ProtectedEffectAccess& access,
                                   invocation::InvocationOutputWriter&)
    {
        const auto* stored = value.TryGet<SAuditState*>();

        if (stored == nullptr || *stored == nullptr || (*stored)->Fixture == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        auto& state = **stored;
        ++state.Calls;

        const int request = 7;

        const auto first =
            access.Perform(state.Fixture->First, information::ValueView::Borrow(request),
                           information::MutableValueView::Borrow(state.FirstResponse));

        if (!first)
        {
            return first;
        }

        // Trusted test control: change live target validity, not its association.
        if (state.InvalidateSecond)
        {
            state.Fixture->SecondProbe.Valid = false;
        }

        const auto second =
            access.Perform(state.Fixture->Second, information::ValueView::Borrow(request),
                           information::MutableValueView::Borrow(state.SecondResponse));

        if (!second)
        {
            const auto retry =
                access.Perform(state.Fixture->First, information::ValueView::Borrow(request),
                               information::MutableValueView::Borrow(state.FirstResponse));

            state.Sticky = second.error() == std::errc::permission_denied && !retry &&
                           retry.error() == second.error();

            // Deliberately ignore the refusal. Publication must still fail.
        }

        return {};
    }

    bool TestMultiEffectInvocation()
    {
        SFixture fixture;
        SGrants grants(fixture);
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();

        SAuditState state{&fixture};
        auto* statePointer = &state;

        const auto endpoint =
            invocation::ProtectedInvocationEndpoint::Create(
                mapping, AuditExecute, information::ValueView::Borrow(statePointer))
                .value();

        constexpr invocation::SProtectedInvocationPolicy policy{
            .Admit = [](const contributions::ContributionBinding& binding,
                        const invocation::ProtectedInvocationEndpoint& selected,
                        contracts::ArgumentSequenceView inputs, authority::AuthorityScopeView,
                        contracts::SArgumentValidationPolicy) -> ue::TResult<void>
            {
                if (!inputs.empty() || selected.State().TryGet<SAuditState*>() == nullptr ||
                    &binding.Contribution().Descriptor() !=
                        &selected.Effects().Contribution().Descriptor())
                {
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                }

                return {};
            }};

        std::vector<std::reference_wrapper<const AuthorityGrant>> references(
            1020, std::cref(grants.FirstRead));

        references.insert(references.end(), grants.Scope.begin(), grants.Scope.end());

        const authority::AuthorityScopeView scope{references};

        const auto firstChecks = fixture.FirstProbe.Checks;
        const auto secondChecks = fixture.SecondProbe.Checks;

        using enum invocation::EInvocationPhase;

        const auto denied =
            invocation::InvokeProtected(fixture.Binding, endpoint, {}, scope.first(1023), policy);

        if (!Check(scope.size() == 1024 && !denied && denied.error().Phase == Admission &&
                       denied.error().Error == std::errc::permission_denied &&
                       !denied.error().BehaviorCalled() && state.Calls == 0 &&
                       fixture.FirstProbe.Checks == firstChecks &&
                       fixture.SecondProbe.Checks == secondChecks &&
                       fixture.FirstProbe.Calls == 0 && fixture.SecondProbe.Calls == 0 &&
                       state.FirstResponse == -1 && state.SecondResponse == -1,
                   "Partial scope denies all effects before target observation"))
        {
            return false;
        }

        const auto allowed =
            invocation::InvokeProtected(fixture.Binding, endpoint, {}, scope, policy);

        if (!Check(allowed && allowed->Arguments().empty() && state.Calls == 1 &&
                       fixture.FirstProbe.Calls == 1 && fixture.SecondProbe.Calls == 1 &&
                       state.FirstResponse == 7 && state.SecondResponse == 7 && !state.Sticky,
                   "Two mapped effects execute with all four exact grants"))
        {
            return false;
        }

        state = SAuditState{&fixture, true};

        const auto refused =
            invocation::InvokeProtected(fixture.Binding, endpoint, {}, scope, policy);

        if (!Check(!refused && refused.error().Phase == Execution &&
                       refused.error().Error == std::errc::permission_denied &&
                       refused.error().BehaviorCalled() && state.Calls == 1 && state.Sticky &&
                       state.FirstResponse == 7 && state.SecondResponse == -1 &&
                       fixture.FirstProbe.Calls == 2 && fixture.SecondProbe.Calls == 1,
                   "Late refusal is sticky and does not undo the first effect"))
        {
            return false;
        }

        fixture.SecondProbe.Valid = true;
        state = SAuditState{&fixture};

        const auto recovered =
            invocation::InvokeProtected(fixture.Binding, endpoint, {}, scope, policy);

        return Check(recovered && recovered->Arguments().empty() && state.Calls == 1 &&
                         fixture.FirstProbe.Calls == 3 && fixture.SecondProbe.Calls == 2 &&
                         state.FirstResponse == 7 && state.SecondResponse == 7 && !state.Sticky,
                     "A new invocation independently checks restored target validity");
    }

    bool TestControlledCoverage()
    {
        SFixture fixture;
        SGrants grants(fixture);
        auto controlled =
            authority::SControlledAuthority::Issue(fixture.Second, fixture.PropertyAt(4)).value();
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();
        const std::array scope{std::cref(grants.FirstRead), std::cref(grants.FirstSpecific),
                               std::cref(grants.SecondRead), std::cref(controlled.Grant)};
        const std::array alternatives{std::cref(grants.FirstRead), std::cref(grants.FirstSpecific),
                                      std::cref(grants.SecondRead), std::cref(controlled.Grant),
                                      std::cref(grants.SecondSpecific)};
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto firstChecks = fixture.FirstProbe.Checks;
        const auto secondChecks = fixture.SecondProbe.Checks;

        fixture.FirstProbe.RevokeOnCheck = &controlled.Revoker;
        fixture.FirstProbe.RevokeAtCheck = firstChecks + 1;

        if (!Check(HasError(mapping.CheckAuthority(scope), denied) &&
                       fixture.FirstProbe.Checks == firstChecks + 1 &&
                       fixture.SecondProbe.Checks == secondChecks &&
                       HasError(mapping.CheckAuthority(scope), denied) &&
                       HasError(mapping.CheckEffectAuthority(fixture.Second, scope), denied) &&
                       fixture.FirstProbe.Checks == firstChecks + 1 &&
                       fixture.SecondProbe.Checks == secondChecks,
                   "Revocation during preflight stops further target observations"))
        {
            return false;
        }

        fixture.FirstProbe.RevokeOnCheck = nullptr;

        return Check(mapping.CheckAuthority(alternatives) &&
                         mapping.CheckEffectAuthority(fixture.Second, alternatives) &&
                         fixture.FirstProbe.Checks == firstChecks + 2 &&
                         fixture.SecondProbe.Checks == secondChecks + 2 &&
                         fixture.FirstProbe.Calls == 0 && fixture.SecondProbe.Calls == 0,
                     "Independent alternatives satisfy the original conjunctive mapping");
    }

    bool TestControlledInvocation()
    {
        SFixture fixture;
        SGrants grants(fixture);
        auto controlled =
            authority::SControlledAuthority::Issue(fixture.Second, fixture.PropertyAt(4)).value();
        const auto mapping = EffectBindings::Create(fixture.Contribution, fixture.Bindings).value();
        const std::array scope{std::cref(grants.FirstRead), std::cref(grants.FirstSpecific),
                               std::cref(grants.SecondRead), std::cref(controlled.Grant)};

        SAuditState state{&fixture};
        auto* statePointer = &state;
        const auto endpoint =
            invocation::ProtectedInvocationEndpoint::Create(
                mapping, AuditExecute, information::ValueView::Borrow(statePointer))
                .value();

        constexpr invocation::SProtectedInvocationPolicy policy{
            .Admit = [](const contributions::ContributionBinding& binding,
                        const invocation::ProtectedInvocationEndpoint& selected,
                        contracts::ArgumentSequenceView inputs, authority::AuthorityScopeView,
                        contracts::SArgumentValidationPolicy) -> ue::TResult<void>
            {
                if (!inputs.empty() || selected.State().TryGet<SAuditState*>() == nullptr ||
                    &binding.Contribution().Descriptor() !=
                        &selected.Effects().Contribution().Descriptor())
                {
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                }

                return {};
            }};

        fixture.SecondProbe.RevokeOnCheck = &controlled.Revoker;
        fixture.SecondProbe.RevokeAtCheck = fixture.SecondProbe.Checks + 2;

        using enum invocation::EInvocationPhase;

        const auto refused =
            invocation::InvokeProtected(fixture.Binding, endpoint, {}, scope, policy);

        if (!Check(!refused && refused.error().Phase == Execution &&
                       refused.error().Error == std::errc::permission_denied &&
                       refused.error().BehaviorCalled() && state.Calls == 1 && state.Sticky &&
                       state.FirstResponse == 7 && state.SecondResponse == -1 &&
                       fixture.FirstProbe.Calls == 1 && fixture.SecondProbe.Calls == 0,
                   "Effect-time revocation prevents execution and remains sticky"))
        {
            return false;
        }

        fixture.SecondProbe.RevokeOnCheck = nullptr;
        state = SAuditState{&fixture};
        const auto firstChecks = fixture.FirstProbe.Checks;
        const auto secondChecks = fixture.SecondProbe.Checks;

        const auto denied =
            invocation::InvokeProtected(fixture.Binding, endpoint, {}, scope, policy);

        if (!Check(!denied && denied.error().Phase == Admission &&
                       denied.error().Error == std::errc::permission_denied &&
                       !denied.error().BehaviorCalled() && state.Calls == 0 &&
                       fixture.FirstProbe.Checks == firstChecks &&
                       fixture.SecondProbe.Checks == secondChecks && state.FirstResponse == -1 &&
                       state.SecondResponse == -1,
                   "An already revoked grant fails admission before target observation"))
        {
            return false;
        }

        const auto recovered =
            invocation::InvokeProtected(fixture.Binding, endpoint, {}, grants.Scope, policy);

        return Check(recovered && recovered->Arguments().empty() && state.Calls == 1 &&
                         !state.Sticky && state.FirstResponse == 7 && state.SecondResponse == 7 &&
                         fixture.FirstProbe.Calls == 2 && fixture.SecondProbe.Calls == 1,
                     "An independent direct scope can authorize a new invocation");
    }
} // namespace

int main()
{
    const std::array results{TestCompleteMapping(),       TestCoverage(),
                             TestMissingMappings(),       TestDuplicateMappings(),
                             TestForeignAssociations(),   TestExactBinding(),
                             TestAllOfPreflight(),        TestCurrentEffectCheck(),
                             TestLiveTargets(),           TestLiveAssociations(),
                             TestMultiEffectInvocation(), TestControlledCoverage(),
                             TestControlledInvocation()};

    for (const bool result : results)
    {
        if (!result)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "SEffectBinding: size=" << sizeof(SEffectBinding)
              << ", alignment=" << alignof(SEffectBinding) << '\n'
              << "EffectBindings: size=" << sizeof(EffectBindings)
              << ", alignment=" << alignof(EffectBindings) << '\n'
              << "All effect binding tests passed.\n";

    return EXIT_SUCCESS;
}
