#pragma once

#include <ue/extension/ExtensionPoints.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <array>
#include <exception>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace ue::extension
{
    inline constexpr std::string_view AuthorityPolicyIdentity = "ue.authority.restrict";
    inline constexpr SVersion AuthorityPolicyVersion{1, 0, 0};
    inline constexpr std::size_t MaxPolicyScope = 64;
    inline constexpr std::size_t MaxPolicyRequirements = 64;
    inline constexpr std::size_t MaxPolicyContext = 128;

    struct SPolicyRequirement
    {
        std::string_view Effect;
        std::string_view Requirement;
    };

    struct SPolicyGrant
    {
        // Position in the original scope. No grant or operation handle.
        std::size_t Index;
        std::optional<std::size_t> Requirement;
        bool Applicable;
    };

    struct SAuthorityPolicyRequest
    {
        std::string_view Target;
        SVersion TargetVersion;
        std::string_view Contract;
        SVersion ContractVersion;
        std::string_view Context;
        std::span<const SPolicyRequirement> Requirements;
        std::span<const SPolicyGrant> Grants;
    };

    using AuthoritySelection = std::vector<std::size_t>;

    enum class EAuthorityPolicyStage
    {
        Select,
        Invoke
    };

    enum class EAuthorityPolicyProfile
    {
        Unsupported,
        TrustedNative
    };

    enum class EAuthorityPolicyPhase
    {
        Selection,
        Admission,
        Policy,
        Subset,
        Renewal,
        ProtectedInvocation
    };

    struct SAuthorityPolicyFacts
    {
        bool PolicyMayHaveRun = false;
        bool TargetMayHaveRun = false;
        std::size_t Selected = 0;
    };

    struct SAuthorityPolicyFailure
    {
        EAuthorityPolicyPhase Phase;
        std::error_code Error;
        SAuthorityPolicyFacts Facts;
        std::optional<invocation::SInvocationFailure> Invocation;
        std::exception_ptr Exception;
    };

    struct SAuthorityPolicySuccess
    {
        invocation::InvocationOutputs Outputs;
        SAuthorityPolicyFacts Facts;
    };

    using AuthorityPolicyResult = std::expected<SAuthorityPolicySuccess, SAuthorityPolicyFailure>;

    // Host evidence, not policy origin or selection metadata, establishes
    // independent live trust and admission. Keep both leases, mappings,
    // input and scope owners valid through invocation and result destruction.
    using AuthorityPolicyAuthorization = bool (*)(EAuthorityPolicyStage,
                                                  const contributions::ContributionBinding&,
                                                  const invocation::InvocationEndpoint&,
                                                  const contributions::ContributionBinding&,
                                                  const invocation::ProtectedInvocationEndpoint&,
                                                  void*) noexcept;

    struct SAuthorityPolicyPolicies
    {
        PointAdmissionOperation Point = nullptr;
        invocation::SInvocationPolicy Policy;
        invocation::SProtectedInvocationPolicy Target;
        AuthorityPolicyAuthorization Authorize = nullptr;
        void* Context = nullptr;
        EAuthorityPolicyProfile Profile = EAuthorityPolicyProfile::Unsupported;
    };

    struct SAuthorityPolicyLimits
    {
        std::size_t Scope;
        std::size_t Requirements;
        std::size_t Arguments;
        std::size_t Selection;
        bool RequireIsolation = false;
    };

    namespace detail
    {
        template <typename T>
        [[nodiscard]] bool AuthorityPolicyRequirement(const contract::InformationRequirement& req,
                                                      std::string_view name,
                                                      std::string_view semantic,
                                                      std::string_view native) noexcept
        {
            if (!req.IsRequired() || req.Name() != name || req.Representation() == nullptr)
                return false;
            const auto& rep = *req.Representation();
            const auto& desc = rep.Descriptor();
            return rep.NativeType() != nullptr && *rep.NativeType() == typeid(T) &&
                   desc.Id().Text() == native && desc.SemanticId().Text() == semantic &&
                   information::VersionsEqual(desc.Version(), AuthorityPolicyVersion) &&
                   information::VersionsEqual(desc.SemanticVersion(), AuthorityPolicyVersion);
        }

        [[nodiscard]] inline bool AuthorityPolicyProfile(contract::ContractView view) noexcept
        {
            if (!view.CheckAssociations())
                return false;
            const auto* declarations = view.Declarations();
            if (declarations == nullptr ||
                declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
                declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete)
                return false;
            for (const auto& property : declarations->Properties())
            {
                if (property.Kind() != contract::EContractPropertyKind::Guarantee)
                    return false;
            }
            const auto& signature = view.Signature();
            return signature.Descriptor().Id().Text() == AuthorityPolicyIdentity &&
                   information::VersionsEqual(signature.Descriptor().Version(),
                                              AuthorityPolicyVersion) &&
                   signature.Inputs().size() == 1 && signature.Outputs().size() == 1 &&
                   AuthorityPolicyRequirement<SAuthorityPolicyRequest>(
                       signature.Inputs().front(), "request", "ue.authority.policy_request",
                       "ue.authority.policy_request.native") &&
                   AuthorityPolicyRequirement<AuthoritySelection>(
                       signature.Outputs().front(), "selection", "ue.authority.selection",
                       "ue.authority.selection.native");
        }

        // Host-only mapping references. Never included in the request.
        struct SPolicyAssociation
        {
            const authority::ProtectedOperation* Operation;
            const contract::ContractProperty* Requirement;
        };

        [[nodiscard]] inline TResult<void>
        CheckPolicyLimits(const authority::EffectBindings& effects,
                          authority::AuthorityScopeView scope,
                          SAuthorityPolicyLimits limits) noexcept
        {
            if (limits.Scope > MaxPolicyScope || limits.Requirements > MaxPolicyRequirements ||
                limits.Selection > MaxPolicyScope || scope.size() > limits.Scope ||
                effects.Bindings().size() > limits.Requirements)
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            std::size_t total = 0;
            for (const auto& binding : effects.Bindings())
            {
                if (binding.Requirements.size() > limits.Requirements - total)
                    return std::unexpected(std::make_error_code(std::errc::value_too_large));
                total += binding.Requirements.size();
            }
            for (std::size_t i = 0; i < scope.size(); ++i)
            {
                if (!scope[i].get().HasValue())
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                for (std::size_t j = 0; j < i; ++j)
                {
                    if (&scope[i].get() == &scope[j].get())
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }
            }
            return {};
        }

        [[nodiscard]] inline std::optional<std::size_t>
        PolicyAssociation(const authority::AuthorityGrant& grant,
                          std::span<const SPolicyAssociation> associations) noexcept
        {
            for (std::size_t i = 0; i < associations.size(); ++i)
            {
                if (grant.Matches(*associations[i].Operation, *associations[i].Requirement))
                    return i;
            }
            return std::nullopt;
        }

        [[nodiscard]] inline bool
        PolicySnapshotMatches(authority::AuthorityScopeView original,
                              authority::AuthorityScopeView current,
                              std::span<const SPolicyAssociation> associations,
                              const authority::EffectBindings& effects) noexcept
        {
            if (original.size() != current.size())
                return false;
            for (std::size_t i = 0; i < original.size(); ++i)
            {
                if (&original[i].get() != &current[i].get())
                    return false;
            }
            std::size_t index = 0;
            for (const auto& mapping : effects.Bindings())
            {
                for (const auto& requirement : mapping.Requirements)
                {
                    if (index >= associations.size() ||
                        associations[index].Operation != &mapping.Operation.get() ||
                        associations[index].Requirement != &requirement.get())
                        return false;
                    ++index;
                }
            }
            return index == associations.size();
        }

        // A selection is not an authorization ticket. Match only exact
        // live held grants against the current protected mappings.
        [[nodiscard]] inline TResult<
            std::vector<std::reference_wrapper<const authority::AuthorityGrant>>>
        RestrictAuthority(authority::AuthorityScopeView original,
                          std::span<const SPolicyAssociation> associations,
                          const AuthoritySelection& selection, std::size_t limit)
        {
            if (selection.size() > limit || selection.size() > original.size() ||
                original.size() > MaxPolicyScope)
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            std::array<bool, MaxPolicyScope> chosen{};
            for (const auto index : selection)
            {
                if (index >= original.size() || chosen[index])
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                chosen[index] = true;
            }
            std::vector<std::reference_wrapper<const authority::AuthorityGrant>> subset;
            subset.reserve(selection.size());
            for (std::size_t i = 0; i < original.size(); ++i)
            {
                if (!chosen[i])
                    continue;
                const auto& grant = original[i].get();
                const auto association = PolicyAssociation(grant, associations);
                if (!association || !grant.IsApplicable(*associations[*association].Operation,
                                                        *associations[*association].Requirement))
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                subset.push_back(original[i]);
            }
            return subset;
        }
    } // namespace detail

    // Synchronous host adapter. It can only remove held authority. All
    // target effects remain mediated by the existing protected endpoint.
    class ExtensionAuthority final
    {
    public:
        [[nodiscard]] static AuthorityPolicyResult
        Invoke(PointCatalog& catalog, const PointHandle& point, const PointBinding& selected,
               const invocation::InvocationEndpoint& provider,
               const contributions::ContributionBinding& target,
               const invocation::ProtectedInvocationEndpoint& endpoint,
               contract::ArgumentSequenceView inputs, authority::AuthorityScopeView scope,
               std::string_view context, SAuthorityPolicyLimits limits,
               SAuthorityPolicyPolicies policies)
        {
            using enum EAuthorityPolicyPhase;
            SAuthorityPolicyFacts facts{};
            auto phase = Selection;
            const auto fail = [&](std::error_code error,
                                  std::optional<invocation::SInvocationFailure> nested = {},
                                  std::exception_ptr exception = {}) -> AuthorityPolicyResult
            {
                return std::unexpected(SAuthorityPolicyFailure{
                    phase, error ? error : make_error_code(EErrorCode::InvalidState), facts, nested,
                    std::move(exception)});
            };

            if (limits.RequireIsolation ||
                policies.Profile != EAuthorityPolicyProfile::TrustedNative)
                return fail(std::make_error_code(std::errc::operation_not_supported));
            if (context.size() > MaxPolicyContext || inputs.size() > limits.Arguments)
                return fail(std::make_error_code(std::errc::value_too_large));
            if (const auto checked = detail::CheckPolicyLimits(endpoint.Effects(), scope, limits);
                !checked)
                return fail(checked.error());
            if (const auto checked = endpoint.Effects().CheckBinding(target); !checked)
                return fail(checked.error());
            phase = Admission;
            if (policies.Point == nullptr || policies.Authorize == nullptr ||
                policies.Policy.Admit == nullptr || policies.Target.Admit == nullptr)
                return fail(std::make_error_code(std::errc::permission_denied));

            try
            {
                // Capture original identity before any admission callback.
                const std::vector original(scope.begin(), scope.end());
                std::vector<detail::SPolicyAssociation> associations;
                std::vector<SPolicyRequirement> requirements;
                for (const auto& mapping : endpoint.Effects().Bindings())
                {
                    for (const auto& requirement : mapping.Requirements)
                    {
                        associations.push_back(
                            {&mapping.Operation.get(), &requirement.get()});
                        requirements.push_back(
                            {mapping.Operation.get().Effect()->Id().Text(),
                             requirement.get().Id().Text()});
                    }
                }
                auto resolved = catalog.ConsumeAt<AuthorityPolicyResult>(
                    point, selected, policies.Point,
                    [&](const contributions::ContributionBinding& binding,
                        const auto& renew) -> TResult<AuthorityPolicyResult>
                    {
                        const auto& policyId = binding.Contribution().Descriptor();
                        const auto& targetId = target.Contribution().Descriptor();
                        phase = Selection;
                        if (!provider.CheckBinding(binding) ||
                            !detail::AuthorityPolicyProfile(binding.RequestedContract()) ||
                            (policyId.Id() == targetId.Id() &&
                             information::VersionsEqual(policyId.Version(), targetId.Version())))
                            return fail(std::make_error_code(std::errc::invalid_argument));
                        phase = Admission;
                        if (!policies.Authorize(EAuthorityPolicyStage::Select, binding, provider,
                                                target, endpoint, policies.Context))
                            return fail(std::make_error_code(std::errc::permission_denied));

                        if (!endpoint.Effects().CheckBinding(target) ||
                            !detail::PolicySnapshotMatches(original, scope, associations,
                                                           endpoint.Effects()))
                            return fail(make_error_code(EErrorCode::InvalidState));
                        std::vector<SPolicyGrant> grants;
                        grants.reserve(original.size());
                        for (std::size_t i = 0; i < original.size(); ++i)
                        {
                            const auto& grant = original[i].get();
                            const auto match = detail::PolicyAssociation(grant, associations);
                            grants.push_back(
                                {i, match,
                                 match && grant.IsApplicable(*associations[*match].Operation,
                                                             *associations[*match].Requirement)});
                        }
                        const auto& contract = target.RequestedContract().Signature().Descriptor();
                        const SAuthorityPolicyRequest request{targetId.Id().Text(),
                                                              targetId.Version(),
                                                              contract.Id().Text(),
                                                              contract.Version(),
                                                              context,
                                                              requirements,
                                                              grants};
                        phase = Policy;
                        const auto& req = binding.RequestedContract().Signature().Inputs().front();
                        const auto value = information::SemanticValueView::Bind(
                            *req.Representation(), information::ValueView::Borrow(request));
                        if (!value)
                            return fail(value.error());
                        const std::array args{contract::SNamedArgument{"request", *value}};
                        facts.PolicyMayHaveRun = true;
                        const auto proposed =
                            invocation::Invoke(binding, provider, args, policies.Policy);
                        if (!proposed)
                        {
                            facts.PolicyMayHaveRun = proposed.error().BehaviorCalled();
                            return fail(proposed.error().Error, proposed.error());
                        }
                        phase = Subset;
                        const auto* field = proposed->Find("selection");
                        const auto* selection =
                            field == nullptr
                                ? nullptr
                                : field->Value.NativeView().TryGet<AuthoritySelection>();
                        if (selection == nullptr)
                            return fail(make_error_code(EErrorCode::InvalidState));
                        // Copy the bounded selection before further callbacks.
                        if (selection->size() > limits.Selection ||
                            selection->size() > original.size())
                            return fail(std::make_error_code(std::errc::value_too_large));
                        const AuthoritySelection indices = *selection;
                        phase = Renewal;
                        if (const auto renewed = renew(); !renewed)
                            return fail(renewed.error());
                        if (!provider.CheckBinding(binding) ||
                            !endpoint.Effects().CheckBinding(target) ||
                            !policies.Authorize(EAuthorityPolicyStage::Invoke, binding, provider,
                                                target, endpoint, policies.Context))
                            return fail(std::make_error_code(std::errc::permission_denied));

                        phase = Subset;
                        if (!detail::PolicySnapshotMatches(original, scope, associations,
                                                           endpoint.Effects()))
                            return fail(make_error_code(EErrorCode::InvalidState));

                        auto subset = detail::RestrictAuthority(original, associations, indices,
                                                                limits.Selection);
                        if (!subset)
                            return fail(subset.error());
                        facts.Selected = subset->size();
                        phase = ProtectedInvocation;
                        facts.TargetMayHaveRun = true;
                        auto result = invocation::InvokeProtected(target, endpoint, inputs, *subset,
                                                                  policies.Target);
                        if (!result)
                        {
                            facts.TargetMayHaveRun = result.error().BehaviorCalled();
                            return fail(result.error().Error, result.error());
                        }
                        return AuthorityPolicyResult{
                            SAuthorityPolicySuccess{std::move(*result), facts}};
                    });
                if (!resolved)
                {
                    phase = Admission;
                    return fail(resolved.error());
                }
                return std::move(*resolved);
            }
            catch (...)
            {
                return fail(make_error_code(EErrorCode::InvalidState), {},
                            std::current_exception());
            }
        }
    };
} // namespace ue::extension
