#pragma once

#include <ue/execution/Completion.hpp>
#include <ue/execution/ExecutionLifecycle.hpp>
#include <ue/execution/ExecutionWorker.hpp>
#include <ue/extension/ExtensionPoints.hpp>

#include <array>
#include <exception>
#include <optional>
#include <semaphore>
#include <stop_token>
#include <thread>

namespace ue::extension
{
    inline constexpr std::string_view DeferredContractIdentity = "ue.executor.deferred";
    inline constexpr SVersion DeferredContractVersion{1, 0, 0};

    struct SDeferredControl
    {
        std::stop_token Stop;
        execution::OptionalDeadline Deadline;
    };

    // A one-shot, borrowed capability to submit the host-selected request.
    // Valid only in the synchronous trusted provider invocation. Never retain,
    // copy, transfer to another thread or invoke from a validator.
    class DeferredSubmission final
    {
    public:
        DeferredSubmission(const DeferredSubmission&) = delete;
        DeferredSubmission& operator=(const DeferredSubmission&) = delete;

        [[nodiscard]] TResult<void> Launch() const noexcept
        {
            return Launch_(Context_);
        }

        [[nodiscard]] const SDeferredControl& Control() const noexcept
        {
            return Control_;
        }

    private:
        friend class ExtensionExecution;
        using LaunchOperation = TResult<void> (*)(void*) noexcept;

        DeferredSubmission(void* context, LaunchOperation launch, SDeferredControl control) noexcept
            : Context_(context), Launch_(launch), Control_(control)
        {
        }

        void* Context_;
        LaunchOperation Launch_;
        SDeferredControl Control_;
    };

    enum class EDeferredAdmissionStage
    {
        Submit,
        Release
    };

    enum class EDeferredTarget
    {
        Unsupported,
        TrustedPureNative
    };

    // Host evidence, not origin metadata, establishes current trust and live
    // provider/target leases. Maintain both through result destruction.
    using DeferredProviderAuthorization = bool (*)(EDeferredAdmissionStage,
                                                   contributions::ContributionView,
                                                   const contributions::ContributionBinding&,
                                                   void*) noexcept;
    using DeferredTargetAuthorization = bool (*)(const contributions::ContributionBinding&,
                                                 const invocation::InvocationEndpoint&,
                                                 void*) noexcept;

    struct SDeferredPolicies
    {
        PointAdmissionOperation Point = nullptr;
        invocation::SInvocationPolicy ProviderInvocation;
        invocation::SInvocationPolicy TargetInvocation;
        DeferredProviderAuthorization Provider = nullptr;
        DeferredTargetAuthorization Target = nullptr;
        void* Context = nullptr;
        EDeferredTarget Profile = EDeferredTarget::Unsupported;
    };

    struct SDeferredLimits
    {
        std::size_t MaxWorkers;
        std::size_t MaxArguments;
        bool RequireIsolation = false;
    };

    enum class EDeferredPhase
    {
        Selection,
        Admission,
        Submission,
        Launch,
        Release,
        Observation,
        Join,
        Target,
        Exception
    };

    struct SDeferredFacts
    {
        execution::EExecutionState State = execution::EExecutionState::Requested;
        bool WorkerLaunched = false;
        bool WorkerEntered = false;
        bool TargetMayHaveRun = false;
        bool CompletionReady = false;
        bool CompletionDelivered = false;
        bool ObservationExpired = false;
        bool StopRequested = false;
    };

    struct SDeferredFailure
    {
        EDeferredPhase Phase;
        std::error_code Error;
        SDeferredFacts Facts;
        std::optional<invocation::SInvocationFailure> Invocation;
        std::exception_ptr Exception;
    };

    struct SDeferredSuccess
    {
        invocation::InvocationOutputs Outputs;
        SDeferredFacts Facts;
    };

    using DeferredResult = std::expected<SDeferredSuccess, SDeferredFailure>;

    namespace detail
    {
        [[nodiscard]] inline TResult<void>
        DeferredBoundary(const SDeferredControl& control) noexcept
        {
            if (control.Stop.stop_requested())
                return std::unexpected(std::make_error_code(std::errc::operation_canceled));
            if (execution::IsExpired(control.Deadline, execution::MonotonicClock::now()))
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            return {};
        }

        [[nodiscard]] inline bool PureDeferredContract(contract::ContractView view) noexcept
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
                if (property.Kind() == contract::EContractPropertyKind::Effect ||
                    property.Kind() == contract::EContractPropertyKind::AuthorityRequirement)
                    return false;
            }
            return true;
        }

        [[nodiscard]] inline bool DeferredProfile(contract::ContractView view) noexcept
        {
            if (!PureDeferredContract(view))
                return false;
            const auto& signature = view.Signature();
            const auto& descriptor = signature.Descriptor();
            const auto inputs = signature.Inputs();
            return descriptor.Id().Text() == DeferredContractIdentity &&
                   information::VersionsEqual(descriptor.Version(), DeferredContractVersion) &&
                   inputs.size() == 1 && signature.Outputs().empty() &&
                   inputs.front().Name() == "submission" && inputs.front().IsRequired() &&
                   inputs.front().Representation()->NativeType() != nullptr &&
                   *inputs.front().Representation()->NativeType() == typeid(DeferredSubmission);
        }

        [[nodiscard]] inline std::unexpected<SDeferredFailure>
        DeferredFailure(EDeferredPhase phase, std::error_code error, SDeferredFacts facts = {},
                        std::optional<invocation::SInvocationFailure> invocation = {},
                        std::exception_ptr exception = {}) noexcept
        {
            return std::unexpected(
                SDeferredFailure{phase, error ? error : make_error_code(EErrorCode::InvalidState),
                                 facts, invocation, std::move(exception)});
        }
    } // namespace detail

    // Synchronous host adapter; actual target invocation occurs on a worker.
    // The caller must keep all borrowed input, definitions, callback state and
    // applicable leases stable until the call and result lifetime end.
    // No detached work, implicit grant or forced interruption.
    class ExtensionExecution final
    {
    public:
        [[nodiscard]] static DeferredResult
        Execute(PointCatalog& catalog, const PointHandle& point, const PointBinding& selected,
                const invocation::InvocationEndpoint& provider,
                const contributions::ContributionBinding& target,
                const invocation::InvocationEndpoint& endpoint,
                contract::ArgumentSequenceView inputs, SDeferredPolicies policies,
                SDeferredLimits limits, SDeferredControl control = {},
                authority::AuthorityScopeView scope = {})
        {
            using enum EDeferredPhase;
            using detail::DeferredFailure;
            SDeferredFacts rejected{.State = execution::EExecutionState::Rejected};
            if (limits.MaxWorkers == 0 || inputs.size() > limits.MaxArguments)
                return DeferredFailure(Selection, std::make_error_code(std::errc::value_too_large),
                                       rejected);
            if (limits.RequireIsolation || !scope.empty() ||
                policies.Profile != EDeferredTarget::TrustedPureNative ||
                !detail::PureDeferredContract(target.RequestedContract()))
                return DeferredFailure(
                    Selection, std::make_error_code(std::errc::operation_not_supported), rejected);
            if (const auto checked = endpoint.CheckBinding(target); !checked)
                return DeferredFailure(Selection, checked.error(), rejected);
            if (policies.Point == nullptr || policies.Provider == nullptr ||
                policies.Target == nullptr || policies.ProviderInvocation.Admit == nullptr ||
                policies.TargetInvocation.Admit == nullptr)
                return DeferredFailure(
                    Admission, std::make_error_code(std::errc::permission_denied), rejected);
            if (const auto boundary = detail::DeferredBoundary(control); !boundary)
            {
                rejected.StopRequested = control.Stop.stop_requested();
                rejected.ObservationExpired =
                    execution::IsExpired(control.Deadline, execution::MonotonicClock::now());
                return DeferredFailure(Selection, boundary.error(), rejected);
            }

            try
            {
                auto selectedResult = catalog.ConsumeAt<DeferredResult>(
                    point, selected, policies.Point,
                    [&](const contributions::ContributionBinding& binding,
                        const auto& renewPoint) -> TResult<DeferredResult>
                    {
                        if (!detail::DeferredProfile(binding.RequestedContract()) ||
                            !provider.CheckBinding(binding) ||
                            (binding.Contribution().Descriptor().Id() ==
                                 target.Contribution().Descriptor().Id() &&
                             information::VersionsEqual(
                                 binding.Contribution().Descriptor().Version(),
                                 target.Contribution().Descriptor().Version())))
                            return DeferredResult{DeferredFailure(
                                Selection, std::make_error_code(std::errc::invalid_argument),
                                rejected)};
                        if (!policies.Provider(EDeferredAdmissionStage::Submit,
                                               binding.Contribution(), target, policies.Context) ||
                            !policies.Target(target, endpoint, policies.Context))
                            return DeferredResult{DeferredFailure(
                                Admission, std::make_error_code(std::errc::permission_denied),
                                rejected)};
                        if (const auto checked =
                                contract::CheckInputs(target.RequestedContract().Signature(),
                                                      inputs, policies.TargetInvocation.Arguments);
                            !checked)
                            return DeferredResult{
                                DeferredFailure(Selection, checked.error(), rejected)};

                        auto channel = execution::TCompletionChannel<void>::Create();
                        if (!channel)
                            return DeferredResult{
                                DeferredFailure(Launch, channel.error(), rejected)};
                        SRun run{target, endpoint, inputs, policies, control, std::move(*channel)};
                        const DeferredSubmission submission{&run, &Submit, control};
                        try
                        {
                            const auto& req =
                                binding.RequestedContract().Signature().Inputs().front();
                            const auto value = information::SemanticValueView::Bind(
                                *req.Representation(), information::ValueView::Borrow(submission));
                            if (!value)
                                return run.Refuse(Submission, value.error());
                            const std::array args{contract::SNamedArgument{"submission", *value}};
                            // Preserve the established invocation pipeline while
                            // enabling submission only during provider behavior,
                            // not admission, property or argument callbacks.
                            const auto admitted = invocation::CheckInvocationAdmission(
                                binding, provider, args, policies.ProviderInvocation.Admit,
                                policies.ProviderInvocation.Arguments);
                            if (!admitted)
                                return run.Refuse(
                                    Submission, admitted.error(),
                                    invocation::SInvocationFailure{
                                        invocation::EInvocationPhase::Admission, admitted.error()});
                            if (run.LaunchError)
                                return run.Refuse(Launch, run.LaunchError);
                            const auto submitted = invocation::detail::InvokeAdmitted(
                                binding, provider, args, policies.ProviderInvocation,
                                [&](invocation::InvocationOutputWriter& writer)
                                {
                                    if (run.LaunchError)
                                        return TResult<void>{std::unexpected(run.LaunchError)};
                                    const SSubmissionGate gate{run};
                                    return provider.Operation()(provider.State(), args, writer);
                                });
                            if (run.LaunchError)
                                return run.Refuse(Launch, run.LaunchError,
                                                  submitted ? std::nullopt
                                                            : std::optional{submitted.error()});
                            if (!submitted)
                                return run.Refuse(Submission, submitted.error().Error,
                                                  submitted.error());
                            if (!run.Worker)
                                return run.Refuse(Launch,
                                                  make_error_code(EErrorCode::InvalidState));
                            if (!run.Lifecycle.Accept() || !run.Lifecycle.MarkPending())
                                return run.Refuse(Launch,
                                                  make_error_code(EErrorCode::InvalidState));
                            if (const auto boundary = detail::DeferredBoundary(control); !boundary)
                                return run.Refuse(Release, boundary.error());
                            if (const auto renewed = renewPoint(); !renewed)
                                return run.Refuse(Release, renewed.error());
                            if (!provider.CheckBinding(binding) ||
                                !policies.Provider(EDeferredAdmissionStage::Release,
                                                   binding.Contribution(), target,
                                                   policies.Context) ||
                                !policies.Target(target, endpoint, policies.Context))
                                return run.Refuse(
                                    Release, std::make_error_code(std::errc::permission_denied));
                            return run.Observe();
                        }
                        catch (...)
                        {
                            return run.Refuse(Exception, make_error_code(EErrorCode::InvalidState),
                                              {}, std::current_exception());
                        }
                    });
                if (!selectedResult)
                    return DeferredFailure(Admission, selectedResult.error(), rejected);
                return std::move(*selectedResult);
            }
            catch (...)
            {
                return DeferredFailure(Exception, make_error_code(EErrorCode::InvalidState),
                                       rejected, {}, std::current_exception());
            }
        }

    private:
        struct SRun
        {
            SRun(const contributions::ContributionBinding& target,
                 const invocation::InvocationEndpoint& endpoint,
                 contract::ArgumentSequenceView inputs, SDeferredPolicies policies,
                 SDeferredControl control, execution::TCompletionChannel<void> channel) noexcept
                : Target(target), Endpoint(endpoint), Inputs(inputs), Policies(policies),
                  Control(control), Channel(std::move(channel))
            {
            }

            ~SRun()
            {
                // In every exceptional path unblock the pending worker before
                // its owner destructor joins. Worker is destroyed first.
                Open(false);
            }

            void Open(bool proceed) noexcept
            {
                if (Worker && !Opened)
                {
                    Proceed = proceed;
                    Opened = true;
                    Gate.release();
                }
            }

            void Work() noexcept
            {
                Gate.acquire();
                if (Proceed)
                {
                    Entered = true;
                    if (const auto started = Lifecycle.Start(); !started)
                        WorkError = started.error();
                    else if (const auto boundary = detail::DeferredBoundary(Control); !boundary)
                        WorkError = boundary.error();
                    else if (!Policies.Target(Target, Endpoint, Policies.Context))
                        WorkError = std::make_error_code(std::errc::permission_denied);
                    else
                    {
                        try
                        {
                            Invoking = true;
                            Result.emplace(invocation::Invoke(Target, Endpoint, Inputs,
                                                              Policies.TargetInvocation));
                        }
                        catch (...)
                        {
                            Failure = std::current_exception();
                        }
                    }
                }
                try
                {
                    if (const auto published = Channel.Producer.Publish(); !published)
                        WorkError = published.error();
                }
                catch (...)
                {
                    Failure = std::current_exception();
                }
                // Abandon an unfulfilled completion so the observer cannot hang.
                Channel.Producer = {};
            }

            [[nodiscard]] SDeferredFacts Facts(bool ready = false, bool delivered = false,
                                               bool expired = false) const noexcept
            {
                return {Lifecycle.State(),
                        Worker.has_value(),
                        Entered,
                        Invoking && (!Result || *Result || Result->error().BehaviorCalled()),
                        ready,
                        delivered,
                        expired,
                        Control.Stop.stop_requested()};
            }

            [[nodiscard]] DeferredResult
            Refuse(EDeferredPhase phase, std::error_code error,
                   std::optional<invocation::SInvocationFailure> nested = {},
                   std::exception_ptr exception = {})
            {
                Open(false);
                if (Worker && Worker->IsJoinable())
                {
                    if (const auto joined = Worker->Join(); !joined)
                    {
                        // Do not observe concurrent lifecycle/result fields.
                        return detail::DeferredFailure(
                            EDeferredPhase::Join, joined.error(),
                            {.State = execution::EExecutionState::Pending,
                             .WorkerLaunched = true,
                             .TargetMayHaveRun = Opened && Proceed});
                    }
                }
                if (Lifecycle.State() == execution::EExecutionState::Requested)
                    (void)Lifecycle.Reject();
                else if (!Lifecycle.IsTerminal())
                    (void)Lifecycle.Terminate();
                const bool expired =
                    execution::IsExpired(Control.Deadline, execution::MonotonicClock::now());
                if (Worker && Channel.Observer.IsValid())
                {
                    const auto ready = Channel.Observer.IsReady();
                    Ready = ready && *ready;
                    if (Ready)
                        Delivered = Channel.Observer.Consume().has_value();
                }
                return detail::DeferredFailure(phase, error, Facts(Ready, Delivered, expired),
                                               nested, std::move(exception));
            }

            [[nodiscard]] DeferredResult Observe()
            {
                using enum EDeferredPhase;
                Open(true);
                const auto observed = Control.Deadline
                                          ? Channel.Observer.WaitUntil(*Control.Deadline)
                                          : Channel.Observer.Wait();
                if (const auto joined = Worker->Join(); !joined)
                    return detail::DeferredFailure(Join, joined.error(),
                                                   {.State = execution::EExecutionState::Pending,
                                                    .WorkerLaunched = true,
                                                    .TargetMayHaveRun = true});
                if (const auto terminated = Lifecycle.Terminate(); !terminated)
                    return detail::DeferredFailure(Join, terminated.error(), Facts());
                const auto readiness = Channel.Observer.IsReady();
                Ready = readiness && *readiness;
                const auto completion = Channel.Observer.Consume();
                Delivered = completion.has_value();
                const bool expired =
                    (!observed && observed.error() == std::errc::timed_out) ||
                    execution::IsExpired(Control.Deadline, execution::MonotonicClock::now());
                const auto facts = Facts(Ready, Delivered, expired);
                if (Failure)
                    return detail::DeferredFailure(
                        Exception, make_error_code(EErrorCode::InvalidState), facts, {}, Failure);
                const auto nested =
                    Result && !*Result ? std::optional{Result->error()} : std::nullopt;
                if (!observed)
                    return detail::DeferredFailure(Observation, observed.error(), facts, nested);
                if (!completion)
                    return detail::DeferredFailure(Observation, completion.error(), facts, nested);
                if (WorkError)
                    return detail::DeferredFailure(Target, WorkError, facts, nested);
                if (const auto boundary = detail::DeferredBoundary(Control); !boundary)
                    return detail::DeferredFailure(Observation, boundary.error(), facts, nested);
                if (!Result)
                    return detail::DeferredFailure(
                        Target, make_error_code(EErrorCode::InvalidState), facts);
                if (!*Result)
                    return detail::DeferredFailure(Target, Result->error().Error, facts,
                                                   Result->error());
                return SDeferredSuccess{std::move(**Result), facts};
            }

            const contributions::ContributionBinding& Target;
            const invocation::InvocationEndpoint& Endpoint;
            contract::ArgumentSequenceView Inputs;
            SDeferredPolicies Policies;
            SDeferredControl Control;
            execution::TCompletionChannel<void> Channel;
            execution::ExecutionLifecycle Lifecycle;
            std::binary_semaphore Gate{0};
            const std::thread::id Owner = std::this_thread::get_id();
            std::optional<invocation::InvocationResult> Result;
            std::exception_ptr Failure;
            std::error_code LaunchError;
            std::error_code WorkError;
            bool Ready = false;
            bool Delivered = false;
            bool LaunchAllowed = false;
            bool Attempted = false;
            bool Opened = false;
            bool Proceed = false;
            bool Entered = false;
            bool Invoking = false;
            std::optional<execution::ExecutionWorker> Worker;
        };

        struct SSubmissionGate
        {
            explicit SSubmissionGate(SRun& run) noexcept : Run(run)
            {
                Run.LaunchAllowed = true;
            }
            ~SSubmissionGate()
            {
                Run.LaunchAllowed = false;
            }
            SSubmissionGate(const SSubmissionGate&) = delete;
            SSubmissionGate& operator=(const SSubmissionGate&) = delete;
            SRun& Run;
        };

        static TResult<void> Submit(void* context) noexcept
        {
            auto& run = *static_cast<SRun*>(context);
            if (std::this_thread::get_id() != run.Owner)
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            if (run.Attempted || !run.LaunchAllowed || run.LaunchError)
            {
                run.LaunchError = make_error_code(EErrorCode::InvalidState);
                return std::unexpected(run.LaunchError);
            }
            run.Attempted = true;
            if (const auto boundary = detail::DeferredBoundary(run.Control); !boundary)
            {
                run.LaunchError = boundary.error();
                return boundary;
            }
            auto worker =
                execution::ExecutionWorker::Start([&run](std::stop_token) noexcept { run.Work(); });
            if (!worker)
            {
                run.LaunchError = worker.error();
                return std::unexpected(run.LaunchError);
            }
            run.Worker.emplace(std::move(*worker));
            return {};
        }
    };
} // namespace ue::extension
