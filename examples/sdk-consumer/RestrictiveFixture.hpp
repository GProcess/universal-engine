#pragma once

#include "PointFixture.hpp"
#include "RestrictivePolicy.hpp"

namespace ue::examples::restrictive
{
    namespace ext = ue::extension;
    namespace seq = ue::examples::sequence;
    namespace auth = ue::authority;

    struct SResource
    {
        unsigned int* Writes;
        int* LastValue;
    };

    struct STargetState
    {
        const auth::ProtectedOperation* Operation;
        unsigned int* Calls;
        auth::AuthorityRevoker* Revoke = nullptr;
        bool IgnoreFailure = false;
        ext::PointCatalog* Catalog = nullptr;
        const ext::PointHandle* Point = nullptr;
        mutable bool ReentryRefused = false;
        int Request = 41;
    };

    TResult<auth::ProtectedOperation>
    MakeResourceOperation(const contract::ContractDeclarations& declarations,
                          const contract::ContractProperty& effect, unsigned int& writes,
                          int& lastValue);
    TResult<void> ProtectedTarget(information::ValueView state, contract::ArgumentSequenceView,
                                  invocation::ProtectedEffectAccess& access,
                                  invocation::InvocationOutputWriter&);
    TResult<void> AdmitTarget(const contributions::ContributionBinding&,
                              const invocation::ProtectedInvocationEndpoint&,
                              contract::ArgumentSequenceView, auth::AuthorityScopeView,
                              contract::SArgumentValidationPolicy);

    template <typename T>
    information::NativeRepresentation Representation(std::string_view name, std::string_view native)
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse(name).value(), ext::AuthorityPolicyVersion)
                .value();
        return information::NativeRepresentation::Create<T>(
                   information::RepresentationDescriptor::Create(
                       information::RepresentationId::Parse(native).value(),
                       ext::AuthorityPolicyVersion, semantic)
                       .value())
            .value();
    }

    struct SFixture
    {
        information::NativeRepresentation Request = Representation<ext::SAuthorityPolicyRequest>(
            "ue.authority.policy_request", "ue.authority.policy_request.native");
        information::NativeRepresentation Selection = Representation<ext::AuthoritySelection>(
            "ue.authority.selection", "ue.authority.selection.native");
        contract::ContractSignature Signature =
            contract::ContractSignature::Create(
                contract::ContractDescriptor::Create(
                    information::ContractId::Parse(ext::AuthorityPolicyIdentity).value(),
                    ext::AuthorityPolicyVersion)
                    .value(),
                {contract::InformationRequirement::Create("request", std::cref(Request),
                                                          contract::EInformationPresence::Required)
                     .value()},
                {contract::InformationRequirement::Create("selection", std::cref(Selection),
                                                          contract::EInformationPresence::Required)
                     .value()})
                .value();
        contract::ContractDeclarations Declarations =
            contract::ContractDeclarations::Create(Signature.Descriptor(), {},
                                                   seq::fixture::Complete)
                .value();
        contract::ContractView View =
            contract::ContractView::Create(Signature, {.Declarations = std::cref(Declarations)})
                .value();
        contributions::ContributionDescriptor Provider = Descriptor("example.restrict.policy");
        contributions::ContributionView ProviderView =
            contributions::ContributionView::Create(Provider, View).value();
        contributions::ContributionBinding ProviderBinding =
            contributions::ContributionBinding::Create(View, ProviderView).value();
        SPolicyState PolicyState{&Selection};
        invocation::InvocationEndpoint PolicyEndpoint =
            invocation::InvocationEndpoint::Create(ProviderView, Select,
                                                   information::ValueView::Borrow(PolicyState))
                .value();

        contract::ContractSignature TargetSignature =
            contract::ContractSignature::Create(
                contract::ContractDescriptor::Create(
                    information::ContractId::Parse("example.restrict.contract").value(), {1, 0, 0})
                    .value(),
                {}, {})
                .value();
        contract::ContractDeclarations TargetDeclarations;
        contract::ContractView TargetView =
            contract::ContractView::Create(TargetSignature,
                                           {.Declarations = std::cref(TargetDeclarations)})
                .value();
        contributions::ContributionDescriptor Target = Descriptor("example.restrict.target");
        contributions::ContributionView TargetContribution =
            contributions::ContributionView::Create(Target, TargetView).value();
        contributions::ContributionBinding TargetBinding =
            contributions::ContributionBinding::Create(TargetView, TargetContribution).value();
        unsigned int Writes = 0;
        int LastValue = 0;
        unsigned int Calls = 0;
        auth::ProtectedOperation Operation = MakeOperation();
        auth::ProtectedOperation ForeignOperation = MakeOperation();
        std::array<std::reference_wrapper<const contract::ContractProperty>, 1> Requirements{
            std::cref(TargetDeclarations.Properties()[1])};
        std::array<auth::SEffectBinding, 1> Mappings{{{std::ref(Operation), Requirements}}};
        auth::EffectBindings Effects =
            auth::EffectBindings::Create(TargetContribution, Mappings).value();
        STargetState TargetState{&Operation, &Calls};
        invocation::ProtectedInvocationEndpoint TargetEndpoint =
            invocation::ProtectedInvocationEndpoint::Create(
                Effects, ProtectedTarget, information::ValueView::Borrow(TargetState))
                .value();
        auth::SControlledAuthority Root =
            auth::SControlledAuthority::Issue(Operation, Requirements[0], {.DelegationDepth = 1})
                .value();
        auth::SControlledAuthority Child = auth::SControlledAuthority::Delegate(Root.Grant).value();
        auth::AuthorityGrant Foreign =
            auth::AuthorityGrant::Issue(ForeignOperation, Requirements[0]).value();
        auth::SControlledAuthority Expired =
            auth::SControlledAuthority::Issue(
                Operation, Requirements[0],
                {.ExpiresAt = std::chrono::steady_clock::time_point::min()})
                .value();
        std::array<std::reference_wrapper<const auth::AuthorityGrant>, 2> Scope{
            std::cref(Child.Grant), std::cref(Foreign)};
        ext::SPointDefinition Definition{
            information::ExtensionPointId::Parse("example.restrict.point").value(),
            {1, 0, 0},
            ProviderView,
            View};
        ext::SPointDefinition OtherDefinition{
            information::ExtensionPointId::Parse("example.restrict.other").value(),
            {1, 0, 0},
            ProviderView,
            View};
        ext::PointCatalog Catalog{{2, 2}};
        ext::PointHandle Point =
            Catalog.RegisterPoint(std::cref(Definition), points::Allow).value();
        ext::PointHandle Other =
            Catalog.RegisterPoint(std::cref(OtherDefinition), points::Allow).value();
        ext::PointBinding Selected = Register();
        bool Active = true;
        bool Renew = true;
        bool RevokeAtRenewal = false;
        bool SubstituteAtAdmission = false;

        explicit SFixture(bool mandatory = false)
            : TargetDeclarations(
                  contract::ContractDeclarations::Create(
                      TargetSignature.Descriptor(), Properties(mandatory), seq::fixture::Complete)
                      .value())
        {
        }

        static std::vector<contract::ContractProperty> Properties(bool mandatory)
        {
            using enum contract::EContractPropertyKind;
            using enum contract::EPropertyRequirement;
            std::vector<contract::ContractProperty> properties;
            properties.push_back(
                contract::ContractProperty::Create(
                    information::ContractPropertyId::Parse("example.resource.update").value(),
                    Effect)
                    .value());
            properties.push_back(
                contract::ContractProperty::Create(
                    information::ContractPropertyId::Parse("example.resource.write").value(),
                    AuthorityRequirement)
                    .value());
            if (mandatory)
                properties.push_back(
                    contract::ContractProperty::Create(
                        information::ContractPropertyId::Parse("example.resource.guarantee")
                            .value(),
                        Guarantee, RequireVerification)
                        .value());
            return properties;
        }

        auth::ProtectedOperation MakeOperation()
        {
            return MakeResourceOperation(TargetDeclarations,
                                         TargetDeclarations.Properties().front(), Writes, LastValue)
                .value();
        }

        static contributions::ContributionDescriptor Descriptor(std::string_view id)
        {
            return contributions::ContributionDescriptor::Create(
                       information::ContributionId::Parse(id).value(), {1, 0, 0},
                       information::ContributionKindId::Parse("example.native").value())
                .value();
        }

        ext::PointBinding Register()
        {
            Catalog
                .Associate(Point, ProviderView, contributions::EContributionAvailability::Available,
                           points::Allow)
                .value();
            return Catalog.ResolveAutomatic(Point).value();
        }

        static bool Authorize(ext::EAuthorityPolicyStage stage,
                              const contributions::ContributionBinding& policy,
                              const invocation::InvocationEndpoint& provider,
                              const contributions::ContributionBinding& target,
                              const invocation::ProtectedInvocationEndpoint& endpoint,
                              void* context) noexcept
        {
            auto& f = *static_cast<SFixture*>(context);
            if (stage == ext::EAuthorityPolicyStage::Invoke && f.RevokeAtRenewal)
                (void)f.Root.Revoker.Revoke();
            if (stage == ext::EAuthorityPolicyStage::Select && f.SubstituteAtAdmission)
                f.Scope[0] = std::cref(f.Child.Grant);
            return &policy.Contribution().Descriptor() == &f.Provider &&
                   &provider == &f.PolicyEndpoint &&
                   &target.Contribution().Descriptor() == &f.Target &&
                   &endpoint == &f.TargetEndpoint && f.Active &&
                   (stage == ext::EAuthorityPolicyStage::Select || f.Renew);
        }

        ext::SAuthorityPolicyPolicies Policies() noexcept
        {
            return {points::Allow,
                    {.Admit = seq::AdmitNode},
                    {.Admit = AdmitTarget},
                    Authorize,
                    this,
                    ext::EAuthorityPolicyProfile::TrustedNative};
        }

        ext::AuthorityPolicyResult Invoke(std::string_view context = "interactive",
                                          ext::SAuthorityPolicyLimits limits = {2, 1, 0, 2})
        {
            return ext::ExtensionAuthority::Invoke(Catalog, Point, Selected, PolicyEndpoint,
                                                   TargetBinding, TargetEndpoint, {}, Scope,
                                                   context, limits, Policies());
        }
    };
} // namespace ue::examples::restrictive
