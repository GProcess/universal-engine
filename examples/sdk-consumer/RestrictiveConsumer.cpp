#include "RestrictiveFixture.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace
{
    namespace demo = ue::examples::restrictive;
    namespace ext = ue::extension;
    using enum ext::EAuthorityPolicyPhase;

    void Require(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    void SuccessAndRefusal()
    {
        demo::SFixture f;
        f.TargetState.Catalog = &f.Catalog;
        f.TargetState.Point = &f.Point;
        const auto result = f.Invoke();
        Require(result && result->Facts.Selected == 1 && result->Facts.PolicyMayHaveRun &&
                    result->Facts.TargetMayHaveRun && f.Writes == 1 && f.Calls == 1 &&
                    f.TargetState.ReentryRefused,
                "Actual protected effect under selected scope");
        const auto refused = f.Invoke("background");
        Require(!refused && refused.error().Phase == ProtectedInvocation &&
                    refused.error().Facts.Selected == 0 &&
                    !refused.error().Facts.TargetMayHaveRun && f.Writes == 1 && f.Calls == 1,
                "Empty restrictive selection is not original scope");
        Require(ue::invocation::InvokeProtected(f.TargetBinding, f.TargetEndpoint, {}, f.Scope,
                                                {.Admit = demo::AdmitTarget})
                        .has_value() &&
                    f.Writes == 2,
                "Direct authority would otherwise suffice");
    }

    void SelectionFailures()
    {
        demo::SFixture f;
        for (const auto mode : {demo::EMode::Duplicate, demo::EMode::Outside, demo::EMode::Foreign,
                                demo::EMode::Oversized})
        {
            f.PolicyState.Mode = mode;
            const auto result = f.Invoke();
            Require(!result && result.error().Phase == Subset && f.Writes == 0 && f.Calls == 0,
                    "Invalid or foreign index rejected");
        }
        f.Scope[1] = std::cref(f.Expired.Grant);
        f.PolicyState.Mode = demo::EMode::Expired;
        Require(!f.Invoke() && f.Writes == 0, "Expired selection rejected");
        f.Scope[1] = std::cref(f.Child.Grant);
        f.PolicyState.Mode = demo::EMode::Normal;
        Require(!f.Invoke() && f.Writes == 0, "Duplicate original reference refused");
        f.Scope[1] = std::cref(f.Foreign);
        f.PolicyState.Mode = demo::EMode::Fail;
        const auto failed = f.Invoke();
        Require(!failed && failed.error().Phase == Policy && failed.error().Invocation &&
                    failed.error().Error == std::errc::io_error,
                "Original policy failure");
        f.PolicyState.Mode = demo::EMode::Throw;
        const auto thrown = f.Invoke();
        Require(!thrown && thrown.error().Exception && thrown.error().Phase == Policy,
                "Policy exception preserved");
        f.PolicyState.Mode = demo::EMode::Normal;
        Require(f.Invoke().has_value(), "Scope reusable after refusal");
    }

    void AdmissionControls()
    {
        demo::SFixture f;
        const auto run = [&](ext::SAuthorityPolicyPolicies policies, const ext::PointHandle& point,
                             const ext::PointBinding& selected)
        {
            return ext::ExtensionAuthority::Invoke(f.Catalog, point, selected, f.PolicyEndpoint,
                                                   f.TargetBinding, f.TargetEndpoint, {}, f.Scope,
                                                   "interactive", {2, 1, 0, 2}, policies);
        };
        Require(!f.Invoke("interactive", {1, 1, 0, 2}) && !f.Invoke("interactive", {2, 0, 0, 2}) &&
                    !f.Invoke("interactive", {2, 1, 0, 2, true}) &&
                    !f.Invoke(std::string(ext::MaxPolicyContext + 1, 'x')),
                "Explicit bounds");
        auto policies = f.Policies();
        policies.Profile = ext::EAuthorityPolicyProfile::Unsupported;
        Require(!run(policies, f.Point, f.Selected), "Unsupported trust profile");
        policies = f.Policies();
        policies.Point = ue::examples::points::Deny;
        Require(!run(policies, f.Point, f.Selected), "Point admission refusal");
        Require(!run(f.Policies(), f.Other, f.Selected), "Wrong point");
        f.Active = false;
        Require(!f.Invoke() && f.PolicyState.Calls == 0, "Inactive policy");
        f.Active = true;
        policies = f.Policies();
        policies.Policy.Admit = demo::seq::DenyNode;
        Require(!run(policies, f.Point, f.Selected) && f.PolicyState.Calls == 0,
                "Independent policy invocation admission");
        f.Renew = false;
        const auto refused = f.Invoke();
        Require(!refused && refused.error().Phase == Renewal && f.Calls == 0,
                "Renewed provider and target admission");
        f.Renew = true;
        f.Catalog
            .WithdrawAssociation(f.Point, f.Provider.Id(), f.Provider.Version(),
                                 ue::examples::points::Allow)
            .value();
        const auto fresh = f.Register();
        const auto calls = f.PolicyState.Calls;
        Require(!f.Invoke() && f.PolicyState.Calls == calls, "Stale association refused");
        f.Catalog
            .SetAvailability(f.Point, f.Provider.Id(), f.Provider.Version(),
                             ue::contributions::EContributionAvailability::Unavailable,
                             ue::examples::points::Allow)
            .value();
        Require(!run(f.Policies(), f.Point, fresh) && f.PolicyState.Calls == calls,
                "Unavailable association refused");
    }

    void ExactScope()
    {
        demo::SFixture f;
        f.Scope[0] = std::cref(f.Root.Grant);
        f.SubstituteAtAdmission = true;
        Require(!f.Invoke() && f.PolicyState.Calls == 0 && f.Writes == 0,
                "Admission cannot substitute original grant identity");
        f.SubstituteAtAdmission = false;
        f.Scope[1] = std::cref(f.Root.Grant);
        const std::array associations{
            ext::detail::SPolicyAssociation{&f.Operation, &f.Requirements[0].get()}};
        const auto ordered = ext::detail::RestrictAuthority(f.Scope, associations, {1, 0}, 2);
        Require(ordered && ordered->size() == 2 && &(*ordered)[0].get() == &f.Child.Grant &&
                    &(*ordered)[1].get() == &f.Root.Grant,
                "Subset preserves original scope order");

        const auto wrongRequirement =
            ue::contract::ContractProperty::Create(
                ue::information::ContractPropertyId::Parse("example.resource.write").value(),
                ue::contract::EContractPropertyKind::AuthorityRequirement)
                .value();
        const std::array wrong{ext::detail::SPolicyAssociation{&f.Operation, &wrongRequirement}};
        Require(!ext::detail::RestrictAuthority(f.Scope, wrong, {0}, 2),
                "Lookalike requirement identity is not exact");
        const auto empty = ext::detail::RestrictAuthority(f.Scope, associations, {}, 2);
        Require(empty && empty->empty(), "Empty subset retained");
    }

    void RevocationAndEffects()
    {
        demo::SFixture renewed;
        renewed.RevokeAtRenewal = true;
        const auto revoked = renewed.Invoke();
        Require(!revoked && revoked.error().Phase == Subset && renewed.Calls == 0 &&
                    renewed.Writes == 0,
                "Ancestor revoked after proposal");
        demo::SFixture effect;
        effect.TargetState.Revoke = &effect.Root.Revoker;
        effect.TargetState.IgnoreFailure = true;
        const auto denied = effect.Invoke();
        Require(!denied && denied.error().Phase == ProtectedInvocation &&
                    denied.error().Invocation && denied.error().Facts.TargetMayHaveRun &&
                    effect.Calls == 1 && effect.Writes == 0,
                "Effect-time revocation cannot be ignored");
        demo::SFixture wrong;
        wrong.TargetState.Operation = &wrong.ForeignOperation;
        wrong.TargetState.IgnoreFailure = true;
        Require(!wrong.Invoke() && wrong.Calls == 1 && wrong.Writes == 0,
                "Wrong operation denied despite original held foreign grant");
        demo::SFixture mandatory{true};
        const auto missing = mandatory.Invoke();
        Require(!missing && missing.error().Invocation &&
                    missing.error().Invocation->Phase ==
                        ue::invocation::EInvocationPhase::MandatoryProperties &&
                    mandatory.Calls == 0 && mandatory.Writes == 0,
                "Protected mandatory property evidence retained");
    }
} // namespace

int main()
{
    try
    {
        SuccessAndRefusal();
        SelectionFailures();
        AdmissionControls();
        ExactScope();
        RevocationAndEffects();
        std::cout << "Extension-provided authority: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
