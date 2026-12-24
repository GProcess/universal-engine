#include "DeferredFixture.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <type_traits>

namespace
{
    namespace demo = ue::examples::deferred;
    namespace ext = ue::extension;
    namespace ex = ue::execution;
    using enum ext::EDeferredPhase;

    static_assert(!std::is_copy_constructible_v<ext::DeferredSubmission>);
    static_assert(!std::is_copy_constructible_v<ext::SDeferredSuccess>);

    void Require(bool value, const char* message)
    {
        if (!value)
            throw std::runtime_error(message);
    }

    void Success()
    {
        demo::SFixture f;
        f.TargetState.Mode = demo::ETargetMode::Reenter;
        f.TargetState.Catalog = &f.Catalog;
        f.TargetState.Point = &f.Point;
        auto result = f.Execute();
        Require(result && demo::seq::HasAnswer(result->Outputs.Arguments(), 21), "Owned result");
        const auto facts = result->Facts;
        Require(facts.State == ex::EExecutionState::Terminated && facts.WorkerLaunched &&
                    facts.WorkerEntered && facts.TargetMayHaveRun && facts.CompletionReady &&
                    facts.CompletionDelivered && !facts.ObservationExpired && !facts.StopRequested,
                "Observed termination");
        Require(f.ProviderState.Calls == 1 && f.TargetState.Calls == 1 &&
                    f.TargetState.Thread != std::this_thread::get_id() &&
                    f.TargetState.ReentryRefused,
                "Independent worker and gated catalog");
        f.Input = 42;
        auto moved = std::move(*result);
        Require(demo::seq::HasAnswer(moved.Outputs.Arguments(), 21) &&
                    result->Outputs.Arguments().empty(),
                "Move-only result retained");
    }

    ue::TResult<void> AttemptLaunchDuringAdmission(const ue::contributions::ContributionBinding&,
                                                   const ue::invocation::InvocationEndpoint&,
                                                   ue::contract::ArgumentSequenceView inputs,
                                                   ue::contract::SArgumentValidationPolicy)
    {
        const auto* submission =
            inputs.front().Value.NativeView().TryGet<ext::DeferredSubmission>();
        Require(submission != nullptr && !submission->Launch(), "Admission cannot launch");
        return {};
    }

    void Refusals()
    {
        demo::SFixture f;
        auto execute = [&](ext::SDeferredPolicies p,
                           const ue::invocation::InvocationEndpoint& endpoint,
                           const ext::PointHandle& point, ext::SDeferredLimits limits = {1, 1})
        {
            return ext::ExtensionExecution::Execute(f.Catalog, point, f.Selected,
                                                    f.ProviderEndpoint, f.TargetBinding, endpoint,
                                                    f.Inputs, p, limits);
        };
        Require(!f.Execute({}, {0, 1}) && !f.Execute({}, {1, 0}) && !f.Execute({}, {1, 1, true}),
                "Capacity and isolation refusal");
        auto policies = f.Policies();
        policies.Profile = ext::EDeferredTarget::Unsupported;
        Require(!execute(policies, f.TargetEndpoint, f.Point), "Untrusted target");
        policies = f.Policies();
        policies.Provider = nullptr;
        Require(!execute(policies, f.TargetEndpoint, f.Point), "Missing provider policy");
        policies = f.Policies();
        policies.Point = ue::examples::points::Deny;
        Require(!execute(policies, f.TargetEndpoint, f.Point), "Point admission");
        Require(!execute(f.Policies(), f.Wrong.Endpoint, f.Point) &&
                    !execute(f.Policies(), f.TargetEndpoint, f.Other),
                "Exact associations");
        f.ProviderActive = false;
        Require(!f.Execute(), "Inactive provider");
        f.ProviderActive = true;
        f.TargetActive = false;
        Require(!f.Execute(), "Inactive target");
        f.TargetActive = true;
        std::stop_source stop;
        stop.request_stop();
        Require(!f.Execute({stop.get_token(), {}}), "Cancellation before admission");
        Require(!f.Execute({{}, ex::Deadline::min()}), "Expired deadline before admission");
        Require(f.ProviderState.Calls == 0 && f.TargetState.Calls == 0, "No behavior on refusal");

        policies = f.Policies();
        policies.ProviderInvocation.Admit = demo::seq::DenyNode;
        Require(!execute(policies, f.TargetEndpoint, f.Point) && f.ProviderState.Calls == 0,
                "Independent provider invocation admission");
        policies = f.Policies();
        policies.ProviderInvocation.Admit = AttemptLaunchDuringAdmission;
        const auto premature = execute(policies, f.TargetEndpoint, f.Point);
        Require(!premature && premature.error().Phase == Launch &&
                    !premature.error().Facts.WorkerLaunched && f.ProviderState.Calls == 0,
                "Admission callback cannot substitute for executor");
        policies = f.Policies();
        policies.TargetInvocation.Admit = demo::seq::DenyNode;
        const auto denied = execute(policies, f.TargetEndpoint, f.Point);
        Require(!denied && denied.error().Phase == Target && denied.error().Invocation &&
                    !denied.error().Facts.TargetMayHaveRun &&
                    denied.error().Facts.State == ex::EExecutionState::Terminated &&
                    f.TargetState.Calls == 0,
                "Independent target invocation admission");

        // A declared effect is refused before provider behavior, even when
        // the host recognizes the exact target and its endpoint.
        demo::SFixture effect{
            {demo::seq::fixture::MakeProperty(ue::contract::EContractPropertyKind::Effect,
                                              ue::contract::EPropertyRequirement::RequireSupport)}};
        Require(!effect.Execute() && effect.ProviderState.Calls == 0 &&
                    effect.TargetState.Calls == 0,
                "Protected/effect target refused");
        const ue::authority::AuthorityGrant emptyGrant;
        const std::array scope{std::cref(emptyGrant)};
        const auto beforeScope = f.ProviderState.Calls;
        Require(!ext::ExtensionExecution::Execute(
                    f.Catalog, f.Point, f.Selected, f.ProviderEndpoint, f.TargetBinding,
                    f.TargetEndpoint, f.Inputs, f.Policies(), {1, 1}, {}, scope) &&
                    f.ProviderState.Calls == beforeScope,
                "Nonempty authority scope refused");

        f.Catalog
            .WithdrawAssociation(f.Point, f.Provider.Id(), f.Provider.Version(),
                                 ue::examples::points::Allow)
            .value();
        const auto fresh = f.Register();
        const auto calls = f.ProviderState.Calls;
        Require(!f.Execute() && f.ProviderState.Calls == calls, "Stale executor refused");
        f.Catalog
            .SetAvailability(f.Point, f.Provider.Id(), f.Provider.Version(),
                             ue::contributions::EContributionAvailability::Unavailable,
                             ue::examples::points::Allow)
            .value();
        Require(!ext::ExtensionExecution::Execute(f.Catalog, f.Point, fresh, f.ProviderEndpoint,
                                                  f.TargetBinding, f.TargetEndpoint, f.Inputs,
                                                  f.Policies(), {1, 1}) &&
                    f.ProviderState.Calls == calls,
                "Unavailable executor refused");
    }

    ue::TResult<ue::contract::SPropertyAssessment>
    VerifyTarget(const ue::invocation::InvocationEndpoint&, const ue::contract::ContractDescriptor&,
                 const ue::contract::ContractProperty&, ue::contract::ArgumentSequenceView)
    {
        return ue::contract::SPropertyAssessment{.Supported = true, .Verified = true};
    }

    void MandatoryProperties()
    {
        demo::SFixture f{{demo::seq::fixture::MakeProperty(
            ue::contract::EContractPropertyKind::Guarantee,
            ue::contract::EPropertyRequirement::RequireVerification)}};
        const auto refused = f.Execute();
        Require(!refused && refused.error().Invocation &&
                    refused.error().Invocation->Phase ==
                        ue::invocation::EInvocationPhase::MandatoryProperties &&
                    !refused.error().Facts.TargetMayHaveRun && f.TargetState.Calls == 0,
                "Mandatory target properties independently checked");
        auto policies = f.Policies();
        policies.TargetInvocation.AssessProperty = VerifyTarget;
        const auto accepted = ext::ExtensionExecution::Execute(
            f.Catalog, f.Point, f.Selected, f.ProviderEndpoint, f.TargetBinding, f.TargetEndpoint,
            f.Inputs, policies, {1, 1});
        Require(accepted && demo::seq::HasAnswer(accepted->Outputs.Arguments(), 21) &&
                    f.TargetState.Calls == 1,
                "Explicit mandatory property evidence");
    }

    void Outcomes()
    {
        demo::SFixture f;
        for (const auto mode :
             {demo::EProviderMode::NoLaunch, demo::EProviderMode::Duplicate,
              demo::EProviderMode::RefuseAfterLaunch, demo::EProviderMode::ThrowAfterLaunch})
        {
            f.ProviderState.Mode = mode;
            const auto result = f.Execute();
            Require(!result && result.error().Facts.State == ex::EExecutionState::Rejected &&
                        !result.error().Facts.TargetMayHaveRun && f.TargetState.Calls == 0,
                    "Provider failure never releases target");
            Require(result.error().Facts.WorkerLaunched == (mode != demo::EProviderMode::NoLaunch),
                    "Actual launch fact");
            if (mode == demo::EProviderMode::ThrowAfterLaunch)
                Require(result.error().Exception != nullptr, "Provider exception retained");
        }
        f.ProviderState.Mode = demo::EProviderMode::Normal;
        f.ProviderRenew = false;
        const auto renewal = f.Execute();
        Require(!renewal && renewal.error().Phase == Release &&
                    renewal.error().Facts.State == ex::EExecutionState::Terminated &&
                    !renewal.error().Facts.TargetMayHaveRun && f.TargetState.Calls == 0,
                "Renewed provider admission before release");
        f.ProviderRenew = true;
        std::stop_source before;
        f.ProviderState.Stop = &before;
        f.ProviderState.Mode = demo::EProviderMode::StopAfterLaunch;
        const auto stopped = f.Execute({before.get_token(), {}});
        Require(!stopped && stopped.error().Error == std::errc::operation_canceled &&
                    stopped.error().Facts.WorkerLaunched && !stopped.error().Facts.TargetMayHaveRun,
                "Stop before work release");
        f.ProviderState.Mode = demo::EProviderMode::Normal;

        f.TargetState.Mode = demo::ETargetMode::Fail;
        const auto failed = f.Execute();
        Require(!failed && failed.error().Phase == Target && failed.error().Invocation &&
                    failed.error().Invocation->BehaviorCalled() &&
                    failed.error().Error == std::errc::io_error,
                "Original target failure");
        f.TargetState.Mode = demo::ETargetMode::Throw;
        const auto thrown = f.Execute();
        Require(!thrown && thrown.error().Phase == Exception && thrown.error().Exception &&
                    thrown.error().Facts.TargetMayHaveRun &&
                    thrown.error().Facts.State == ex::EExecutionState::Terminated,
                "Worker exception contained and joined");
        std::stop_source during;
        f.TargetState.Stop = &during;
        f.TargetState.Mode = demo::ETargetMode::Stop;
        const auto cancelled = f.Execute({during.get_token(), {}});
        Require(!cancelled && cancelled.error().Error == std::errc::operation_canceled &&
                    cancelled.error().Facts.TargetMayHaveRun &&
                    cancelled.error().Facts.StopRequested &&
                    cancelled.error().Facts.State == ex::EExecutionState::Terminated,
                "Cancellation during actual invocation, no published partial result");
        f.TargetState.Mode = demo::ETargetMode::WaitDeadline;
        const auto deadline = ex::MonotonicClock::now() + std::chrono::seconds(1);
        f.TargetState.Deadline = deadline;
        const auto expired = f.Execute({{}, deadline});
        Require(!expired && expired.error().Error == std::errc::timed_out &&
                    expired.error().Facts.ObservationExpired &&
                    expired.error().Facts.State == ex::EExecutionState::Terminated,
                "Deadline observation distinct from actual joined termination");
        f.TargetState.Mode = demo::ETargetMode::Normal;
        Require(f.Execute().has_value(), "Scope reusable after failures");
    }
} // namespace

int main()
{
    try
    {
        Success();
        Refusals();
        MandatoryProperties();
        Outcomes();
        std::cout << "Extension-provided execution: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
