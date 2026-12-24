#include "DeferredBenchmarkOperations.hpp"

namespace ue::benchmarks::deferred
{
    bool Direct(examples::deferred::SFixture& f)
    {
        // Fixed trusted provider reference, same prepared target, one worker
        // and completion channel. Selection/registration excluded.
        auto policy = f.Policies();
        const contributions::SContributionRegistration registration{
            f.ProviderView, contributions::EContributionAvailability::Available};
        if (!policy.Point(extension::EPointAction::Consume, f.Definition, &registration) ||
            !policy.Provider(extension::EDeferredAdmissionStage::Submit, f.ProviderView,
                             f.TargetBinding, policy.Context) ||
            !policy.Target(f.TargetBinding, f.TargetEndpoint, policy.Context))
            return false;
        auto channel = execution::TCompletionChannel<void>::Create();
        if (!channel)
            return false;
        std::optional<invocation::InvocationResult> output;
        execution::ExecutionLifecycle lifecycle;
        if (!lifecycle.Accept() || !lifecycle.MarkPending() ||
            !policy.Point(extension::EPointAction::Consume, f.Definition, &registration) ||
            !policy.Provider(extension::EDeferredAdmissionStage::Release, f.ProviderView,
                             f.TargetBinding, policy.Context))
            return false;
        auto worker = execution::ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                try
                {
                    if (lifecycle.Start() &&
                        policy.Target(f.TargetBinding, f.TargetEndpoint, policy.Context))
                        output.emplace(invocation::Invoke(f.TargetBinding, f.TargetEndpoint,
                                                          f.Inputs, policy.TargetInvocation));
                    (void)channel->Producer.Publish();
                }
                catch (...)
                {
                    channel->Producer = {};
                }
            });
        if (!worker)
            return false;
        const auto ready = channel->Observer.Wait();
        const auto joined = worker->Join();
        return ready && joined && lifecycle.Terminate() && channel->Observer.Consume() && output &&
               *output && examples::sequence::HasAnswer((*output)->Arguments(), 21);
    }

    bool Mediated(examples::deferred::SFixture& f)
    {
        const auto result = f.Execute();
        return result && result->Facts.State == execution::EExecutionState::Terminated &&
               examples::sequence::HasAnswer(result->Outputs.Arguments(), 21);
    }
} // namespace ue::benchmarks::deferred
