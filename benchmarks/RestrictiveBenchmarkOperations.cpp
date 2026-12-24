#include "RestrictiveBenchmarkOperations.hpp"

namespace ue::benchmarks::restrictive
{
    bool Direct(examples::restrictive::SFixture& f)
    {
        namespace ext = ue::extension;
        // Fixed explicitly admitted provider, same descriptive request,
        // selection, renewal, exact subset check and protected invocation.
        const auto policies = f.Policies();
        const contributions::SContributionRegistration registration{
            f.ProviderView, contributions::EContributionAvailability::Available};
        if (!policies.Point(ext::EPointAction::Consume, f.Definition, &registration) ||
            !policies.Authorize(ext::EAuthorityPolicyStage::Select, f.ProviderBinding,
                                f.PolicyEndpoint, f.TargetBinding, f.TargetEndpoint,
                                policies.Context))
            return false;
        const std::vector original(f.Scope.begin(), f.Scope.end());
        const std::vector<ext::detail::SPolicyAssociation> associations{
            {&f.Operation, &f.Requirements[0].get()}};
        const std::vector<ext::SPolicyRequirement> requirements{
            {f.Operation.Effect()->Id().Text(), f.Requirements[0].get().Id().Text()}};
        std::vector<ext::SPolicyGrant> grants;
        grants.reserve(original.size());
        for (std::size_t i = 0; i < original.size(); ++i)
        {
            const auto& grant = original[i].get();
            const auto match = ext::detail::PolicyAssociation(grant, associations);
            grants.push_back({i, match,
                              match && grant.IsApplicable(*associations[*match].Operation,
                                                          *associations[*match].Requirement)});
        }
        const ext::SAuthorityPolicyRequest request{f.Target.Id().Text(),
                                                   f.Target.Version(),
                                                   f.TargetSignature.Descriptor().Id().Text(),
                                                   f.TargetSignature.Descriptor().Version(),
                                                   "interactive",
                                                   requirements,
                                                   grants};
        const auto value =
            information::SemanticValueView::Bind(f.Request, information::ValueView::Borrow(request))
                .value();
        const std::array args{contract::SNamedArgument{"request", value}};
        const auto proposed =
            invocation::Invoke(f.ProviderBinding, f.PolicyEndpoint, args, policies.Policy);
        if (!proposed)
            return false;
        const auto* field = proposed->Find("selection");
        const auto* selection = field == nullptr
                                    ? nullptr
                                    : field->Value.NativeView().TryGet<ext::AuthoritySelection>();
        if (selection == nullptr || selection->size() > 2)
            return false;
        const ext::AuthoritySelection indices = *selection;
        if (!policies.Point(ext::EPointAction::Consume, f.Definition, &registration) ||
            !f.PolicyEndpoint.CheckBinding(f.ProviderBinding) ||
            !f.TargetEndpoint.Effects().CheckBinding(f.TargetBinding) ||
            !policies.Authorize(ext::EAuthorityPolicyStage::Invoke, f.ProviderBinding,
                                f.PolicyEndpoint, f.TargetBinding, f.TargetEndpoint,
                                policies.Context))
            return false;
        if (!ext::detail::PolicySnapshotMatches(original, f.Scope, associations,
                                                f.TargetEndpoint.Effects()))
            return false;
        const auto subset = ext::detail::RestrictAuthority(original, associations, indices, 2);
        if (!subset)
            return false;
        const auto before = f.Writes;
        const auto result = invocation::InvokeProtected(f.TargetBinding, f.TargetEndpoint, {},
                                                        *subset, policies.Target);
        return result && f.Writes == before + 1;
    }

    bool Mediated(examples::restrictive::SFixture& f)
    {
        const auto before = f.Writes;
        const auto result = f.Invoke();
        return result && result->Facts.Selected == 1 && f.Writes == before + 1;
    }
} // namespace ue::benchmarks::restrictive
