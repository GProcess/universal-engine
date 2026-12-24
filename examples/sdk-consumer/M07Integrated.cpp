#include "M07Integrated.hpp"

#include "DeferredFixture.hpp"
#include "FramedFixture.hpp"
#include "RecursiveFixture.hpp"
#include "RestrictiveFixture.hpp"

#include <chrono>
#include <iostream>
#include <stdexcept>

#if defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace ue::examples::m07
{
    namespace
    {
        namespace comp = ue::composition;
        namespace ext = ue::extension;
        namespace ctrl = ue::examples::control;
        namespace rec = ue::examples::recursive;
        namespace def = ue::examples::deferred;
        namespace frm = ue::examples::framed;
        namespace auth = ue::examples::restrictive;

        enum class EScenario
        {
            Normal,
            BadLimits,
            StaleExecutor,
            CancelWorker,
            Deadline,
            Isolation,
            PartialTransfer,
            BadFrame,
            PolicyDenied,
            Revoked,
            EffectRevoked
        };

        void Require(bool condition, const char* message)
        {
            if (!condition)
                throw std::runtime_error(message);
        }

        // Each phase returns a copied scalar after destroying its result
        // owners. Construction of stable fixtures is outside measurements.
        // Allocation tracking is calling-thread only; worker and OS costs
        // are not included. Individual timing samples are reported.
        template <typename Operation>
        int Phase(std::string_view label, std::string_view name, Operation operation)
        {
#if defined(UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK)
            ue::benchmarks::SAllocationStats stats{};
            int value = 0;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                value = operation();
            }
            std::cout << "M07 " << label << ' ' << name
                      << " calling_thread_allocations=" << stats.Allocations
                      << " calling_thread_bytes=" << stats.RequestedBytes
                      << " calling_thread_frees=" << stats.Deallocations << '\n';
            return value;
#elif defined(UE_EXTENSION_LOADING_BENCHMARK)
            const auto start = std::chrono::steady_clock::now();
            const auto value = operation();
            const auto time =
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                    .count();
            std::cout << "M07 " << label << ' ' << name << " sample_us=" << time << '\n';
            return value;
#else
            (void)label;
            (void)name;
            return operation();
#endif
        }

        template <typename Fixture> ext::PointBinding Select(Fixture& f)
        {
            const auto entries = f.Catalog.Discover(f.Point);
            Require(entries && entries->size() == 1 &&
                        &entries->front().Contribution.Descriptor() == &f.Provider,
                    "Exact provider discovery");
            return f.Catalog.Resolve(f.Point, f.Provider.Id(), f.Provider.Version()).value();
        }

        bool Pipeline(int scalar, EScenario scenario, bool fixed, std::string_view label)
        {
            auth::SFixture authority;
            const auto noEffect = [&]
            {
                Require(authority.Writes == 0 && authority.LastValue == 0 && authority.Calls == 0 &&
                            authority.PolicyState.Calls == 0,
                        "Earlier refusal must prevent authority policy and effect");
                return false;
            };

            rec::SFixture composition;
            composition.Control.Initial.Value = scalar;
            composition.Control.Predicate.State.Target = 43;
            const comp::SComposedEndpoint conditional{
                composition.Leaf.View,
                comp::SComposedControl{composition.Control.Conditional, ctrl::Policy}};
            const comp::SControlScopes scopes{composition.EmptyScope, composition.EmptyScope,
                                              composition.EmptyScope};
            const int expectedBranch = scalar < 43 ? scalar : scalar * 2;
            const int branch = Phase(
                label, "conditional",
                [&]
                {
                    if (fixed)
                    {
                        Require(rec::Admit(composition.Leaf.Binding, conditional,
                                           composition.Control.Inputs, {})
                                    .has_value(),
                                "Fixed conditional admission");
                        const auto result = composition.Control.Conditional.ExecuteScoped(
                            composition.Control.Inputs, ctrl::Policy, scopes);
                        Require(result && result->CompletedInvocations() == 2 &&
                                    result->SelectedBranch() == (scalar < 43),
                                "Fixed conditional result");
                        const auto* number = ctrl::Answer(result->Arguments());
                        if (number == nullptr)
                            throw std::runtime_error("Missing scalar output");
                        Require(number->Value == expectedBranch, "Branch value");
                        return number->Value;
                    }
                    const auto result = comp::RecursiveExecution::Execute(
                        composition.Leaf.Binding, conditional, composition.Control.Inputs,
                        rec::Policy, composition.Scopes, {1, 7, 3});
                    Require(result && result->CompletedInvocations() == 2, "Recursive conditional");
                    const auto* number = ctrl::Answer(result->Arguments());
                    if (number == nullptr)
                        throw std::runtime_error("Missing scalar output");
                    Require(number->Value == expectedBranch, "Branch value");
                    return number->Value;
                });

            // Explicit scalar transfer after the previous result is destroyed.
            composition.Control.Initial.Value = branch;
            composition.Control.Predicate.State.Target = branch + 2;
            if (scenario == EScenario::BadLimits)
            {
                const auto refused = composition.Execute({0, 32, 8});
                Require(!refused && refused.error().Phase == comp::ERecursivePhase::Preflight &&
                            refused.error().CompletedInvocations == 0 &&
                            composition.Control.Body.State.Calls == 0,
                        "Invalid recursive limit");
                return noEffect();
            }
            unsigned int destroyed = 0;
            composition.Control.Body.State.Destroyed = &destroyed;
            composition.Control.Finalizer.State.Destroyed = &destroyed;
            const int composed =
                Phase(label, "repetition",
                      [&]
                      {
                          if (fixed)
                          {
                              Require(rec::Admit(composition.Leaf.Binding, composition.LeafEndpoint,
                                                 composition.Control.Inputs, {})
                                          .has_value(),
                                      "Fixed repetition admission");
                              const auto result = composition.Control.Repetition.ExecuteScoped(
                                  composition.Control.Inputs, ctrl::Policy, scopes);
                              Require(result && result->CompletedIterations() == 2 &&
                                          result->CompletedInvocations() == 6,
                                      "Fixed repetition");
                              const auto* number = ctrl::Answer(result->Arguments());
                              if (number == nullptr)
                                  throw std::runtime_error("Missing scalar output");
                              Require(number->Value == branch + 2 && number->Previous != nullptr,
                                      "Retained repetition output");
                              return number->Value;
                          }
                          const auto result = composition.Execute();
                          Require(result && result->CompletedInvocations() == 6,
                                  "Nested reusable repetition");
                          const auto* number = ctrl::Answer(result->Arguments());
                          if (number == nullptr)
                              throw std::runtime_error("Missing scalar output");
                          Require(number->Value == branch + 2 && number->Previous != nullptr,
                                  "Retained nested output");
                          return number->Value;
                      });
            Require(destroyed == 3 && composition.Control.Body.State.Calls == 2,
                    "Owned nested results released");

            def::SFixture executor;
            executor.Input = composed;
            const auto execution = Select(executor);
            std::stop_source workerStop;
            ext::SDeferredControl control{};
            ext::SDeferredLimits executionLimits{1, 1};
            if (scenario == EScenario::StaleExecutor)
            {
                executor.Catalog
                    .WithdrawAssociation(executor.Point, executor.Provider.Id(),
                                         executor.Provider.Version(), points::Allow)
                    .value();
                (void)executor.Register();
            }
            if (scenario == EScenario::CancelWorker)
            {
                executor.TargetState.Mode = def::ETargetMode::Stop;
                executor.TargetState.Stop = &workerStop;
                control.Stop = workerStop.get_token();
            }
            if (scenario == EScenario::Deadline)
                control.Deadline = ue::execution::Deadline::min();
            if (scenario == EScenario::Isolation)
                executionLimits.RequireIsolation = true;
            const int executed = Phase(
                label, "deferred",
                [&]
                {
                    const auto result = ext::ExtensionExecution::Execute(
                        executor.Catalog, executor.Point, execution, executor.ProviderEndpoint,
                        executor.TargetBinding, executor.TargetEndpoint, executor.Inputs,
                        executor.Policies(), executionLimits, control);
                    if (scenario == EScenario::StaleExecutor || scenario == EScenario::Deadline ||
                        scenario == EScenario::Isolation)
                    {
                        Require(!result && !result.error().Facts.WorkerLaunched &&
                                    executor.ProviderState.Calls == 0 &&
                                    executor.TargetState.Calls == 0,
                                "Executor refusal before behavior");
                        if (scenario == EScenario::Deadline)
                            Require(result.error().Error == std::errc::timed_out,
                                    "Deadline identity");
                        return -1;
                    }
                    if (scenario == EScenario::CancelWorker)
                    {
                        Require(!result && result.error().Error == std::errc::operation_canceled &&
                                    result.error().Facts.State ==
                                        ue::execution::EExecutionState::Terminated &&
                                    result.error().Facts.TargetMayHaveRun &&
                                    result.error().Facts.StopRequested,
                                "Cooperative stop and actual joined termination");
                        return -1;
                    }
                    Require(result &&
                                result->Facts.State == ue::execution::EExecutionState::Terminated &&
                                result->Facts.CompletionDelivered && result->Facts.WorkerEntered &&
                                executor.TargetState.Thread != std::this_thread::get_id() &&
                                def::seq::HasAnswer(result->Outputs.Arguments(), composed + 1),
                            "Actual typed deferred result");
                    return *result->Outputs.Arguments().front().Value.NativeView().TryGet<int>();
                });
            if (executed < 0)
                return noEffect();

            // Explicit portable u32 little-endian request representation.
            // The independent responder reverses it to big-endian bytes.
            frm::SFixture interaction;
            const auto codec = Select(interaction);
            interaction.Input.clear();
            const auto number = static_cast<std::uint32_t>(executed);
            for (unsigned int i = 0; i < 4; ++i)
                interaction.Input.push_back(static_cast<std::byte>((number >> (8 * i)) & 255U));
            std::stop_source streamStop;
            ext::SInteractionControl exchangeControl{};
            if (scenario == EScenario::PartialTransfer)
            {
                interaction.Stop = &streamStop;
                exchangeControl.Stop = streamStop.get_token();
            }
            if (scenario == EScenario::BadFrame)
                interaction.CodecState.Mode = frm::ECodecMode::WrongCorrelation;
            const int received = Phase(
                label, "interaction",
                [&]
                {
                    const auto result = ext::ExtensionInteraction::Exchange(
                        interaction.Catalog, interaction.Point, codec, interaction.CodecEndpoint,
                        {interaction.FirstBinding, interaction.FirstEndpoint},
                        {interaction.SecondBinding, interaction.SecondEndpoint}, interaction.Input,
                        42, {64, 3, 1}, interaction.Policies(), exchangeControl);
                    if (scenario == EScenario::PartialTransfer)
                    {
                        Require(!result &&
                                    result.error().Phase ==
                                        ext::EInteractionPhase::TransferRequest &&
                                    result.error().Error == std::errc::operation_canceled &&
                                    result.error().Facts.Request.Accepted == 3 &&
                                    result.error().Facts.Request.Received == 0 &&
                                    result.error().Facts.Request.Closed &&
                                    !result.error().Facts.Request.EndOfStream &&
                                    interaction.SecondState.Calls == 0,
                                "Partial transfer refusal");
                        return -1;
                    }
                    if (scenario == EScenario::BadFrame)
                    {
                        Require(!result &&
                                    result.error().Phase == ext::EInteractionPhase::DecodeRequest &&
                                    result.error().Facts.Request.EndOfStream &&
                                    interaction.SecondState.Calls == 0,
                                "Mismatched correlation refused");
                        return -1;
                    }
                    Require(
                        result && result->Reply.size() == 4 && result->Facts.Request.EndOfStream &&
                            result->Facts.Reply.EndOfStream &&
                            result->Facts.Request.Accepted == 18 &&
                            result->Facts.Request.Received == 18 &&
                            result->Facts.Reply.Accepted == 18 &&
                            result->Facts.Reply.Received == 18 &&
                            result->Facts.Request.Backpressure > 0 &&
                            result->Facts.Reply.Backpressure > 0 && result->Facts.CodecCalls == 4,
                        "Observed complete round trip");
                    std::uint32_t decoded = 0;
                    for (const auto byte : result->Reply)
                        decoded = (decoded << 8) | std::to_integer<std::uint32_t>(byte);
                    Require(decoded == number, "Decoded typed reply");
                    return static_cast<int>(decoded);
                });
            if (received < 0)
                return noEffect();

            // The stable trusted target state explicitly carries the received
            // scalar to the typed protected resource operation. No grant was
            // transferred through composition, execution or interaction.
            authority.TargetState.Request = received;
            const auto policy = Select(authority);
            if (scenario == EScenario::Revoked)
                authority.RevokeAtRenewal = true;
            if (scenario == EScenario::EffectRevoked)
            {
                authority.TargetState.Revoke = &authority.Root.Revoker;
                authority.TargetState.IgnoreFailure = true;
            }
            const int effect = Phase(
                label, "authority-effect",
                [&]
                {
                    const auto result = ext::ExtensionAuthority::Invoke(
                        authority.Catalog, authority.Point, policy, authority.PolicyEndpoint,
                        authority.TargetBinding, authority.TargetEndpoint, {}, authority.Scope,
                        scenario == EScenario::PolicyDenied ? "background" : "interactive",
                        {2, 1, 0, 2}, authority.Policies());
                    if (scenario == EScenario::PolicyDenied || scenario == EScenario::EffectRevoked)
                    {
                        Require(!result &&
                                    result.error().Phase ==
                                        ext::EAuthorityPolicyPhase::ProtectedInvocation &&
                                    result.error().Invocation && authority.Writes == 0 &&
                                    authority.LastValue == 0,
                                "Original protected failure retained");
                        Require(authority.Calls == (scenario == EScenario::EffectRevoked ? 1U : 0U),
                                "Effect refusal progress");
                        return -1;
                    }
                    if (scenario == EScenario::Revoked)
                    {
                        Require(!result &&
                                    result.error().Phase == ext::EAuthorityPolicyPhase::Subset &&
                                    authority.Calls == 0 && authority.Writes == 0 &&
                                    authority.LastValue == 0,
                                "Revoked ancestor refused");
                        return -1;
                    }
                    Require(result && result->Facts.Selected == 1 &&
                                result->Facts.TargetMayHaveRun && authority.Calls == 1 &&
                                authority.Writes == 1 && authority.LastValue == received,
                            "Observed data-dependent protected update");
                    return authority.LastValue;
                });
            if (effect < 0)
                return false;
            Require(effect == expectedBranch + 3, "End-to-end data dependence");
            return true;
        }
    } // namespace

    void Run(std::uint64_t scalar, bool adversarial, bool fixed, std::string_view label)
    {
        Require(scalar == 42 || scalar == 44, "Bounded native scalar input");
        Require(Pipeline(static_cast<int>(scalar), EScenario::Normal, fixed, label),
                "Integrated success");
        if (adversarial)
        {
            for (const auto scenario :
                 {EScenario::BadLimits, EScenario::StaleExecutor, EScenario::CancelWorker,
                  EScenario::Deadline, EScenario::Isolation, EScenario::PartialTransfer,
                  EScenario::BadFrame, EScenario::PolicyDenied, EScenario::Revoked,
                  EScenario::EffectRevoked})
            {
                Require(!Pipeline(static_cast<int>(scalar), scenario, false, label),
                        "Integrated adversarial control");
            }
        }
    }
} // namespace ue::examples::m07
