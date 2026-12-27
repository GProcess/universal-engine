#include "Discovery.hpp"

#include "CompositionSelection.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace ue::host
{
    namespace
    {
        using Binding = contributions::ContributionBinding;
        using Inputs = contract::ArgumentSequenceView;
        using Profile = contract::detail::EScalarProfile;

        struct STarget
        {
            const SOffer& Offer;
            const SInvocationPolicy& Policy;
            SOutcome& Result;
            SDeadline Deadline;
        };
        TResult<void> CheckTarget(const STarget& target)
        {
            if (!target.Policy.Perform)
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            return {};
        }

        TResult<void> Perform(STarget& target, const std::uint64_t& input, std::uint64_t& output)
        {
            auto& result = target.Result;
            if (!result.CheckDeadline(target.Deadline, EPhase::Execution))
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            if (result.ManagedEffect != EEffect::None)
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            result.ManagedEffect = EEffect::Entered;
            const auto policy = target.Policy;
            try
            {
                const auto performed = policy.Perform(target.Offer, input, output, policy.Context);
                if (performed)
                    result.ManagedEffect = EEffect::Completed;
                return performed;
            }
            catch (...)
            {
                result.ManagedEffect = EEffect::Unknown;
                throw;
            }
        }

        TResult<void> Admit(const Binding& binding, const invocation::InvocationEndpoint& endpoint,
                            Inputs, contract::SArgumentValidationPolicy)
        {
            return endpoint.CheckBinding(binding);
        }

        TResult<void> AdmitProtected(const Binding& binding,
                                     const invocation::ProtectedInvocationEndpoint& endpoint,
                                     Inputs, authority::AuthorityScopeView scope,
                                     contract::SArgumentValidationPolicy)
        {
            if (const auto checked = endpoint.Effects().CheckBinding(binding); !checked)
                return checked;
            return endpoint.Effects().CheckAuthority(scope);
        }

    } // namespace

    // One synchronous visitor. No borrowed view, operation, grant or producer
    // output crosses the discovery boundary.
    class Invocation final
    {
    public:
        Invocation(Environment& owner, const SProfile& profile, const SRequest& request,
                   SDeadline deadline, EOutcomeSchema schema) noexcept
            : Owner_(owner), Profile_(profile), Request_(request), Deadline_(deadline),
              Schema_(schema)
        {
        }

        SOutcome Run()
        {
            if (!Result_.CheckDeadline(Deadline_, EPhase::Selection))
                return Result_;
            if (Owner_.State_ != EEnvironmentState::Running)
                return {ECode::Denied, EPhase::Admission};
            if (!FitsInventory({&Profile_, 1}, Owner_.Config_.MaxContributions()))
                return {ECode::LimitExceeded, EPhase::Selection};
            const auto selected =
                SelectOffer(Profile_, Request_.Contribution, Request_.ContributionVersion,
                            Request_.Contract, Request_.ContractVersion);
            if (!selected)
                return {selected.error(), EPhase::Selection};
            // Schema 1 cannot report external dispatch or cleanup uncertainty.
            if (!Profile_.External.empty() && Schema_ != EOutcomeSchema::Transport)
                return {ECode::Incompatible, EPhase::Selection};
            Offer_ = selected->Offer;
            Module_ = selected->Module;
            External_ = selected->External;
            if (!Profile_.Invocation.Admit)
                return {ECode::Denied, EPhase::Admission};

            if (External_)
            {
                const auto representation = Offer_->Contract.Signature().Inputs().front()
                                                .Representation();
                const auto value = information::SemanticValueView::Bind(
                    *representation, information::ValueView::Borrow(Request_.Input));
                if (!value || !value->Validate())
                    return {ECode::InvalidRequest, EPhase::Admission};
                if (contract::detail::ClassifyScalarProfile(Offer_->Contract) ==
                        Profile::ProtectedScalar &&
                    (!Profile_.Invocation.Approve || !Profile_.Invocation.Perform))
                    return {ECode::Denied, EPhase::Admission};
                Owner_.State_ = EEnvironmentState::Invoking;
                const Environment::SCallCleanup restore{Owner_};
                if (!Profile_.Invocation.Admit(*Offer_, Request_.Input,
                                               Profile_.Invocation.Context))
                    return {ECode::Denied, EPhase::Admission};
                if (!Result_.CheckDeadline(Deadline_, EPhase::Admission))
                    return Result_;
            }
            const auto mode = Schema_ == EOutcomeSchema::Transport
                                  ? EDiscoveryMode::IncludeExternal
                                  : EDiscoveryMode::NativeOnly;
            const auto report = Discovery::Run(Owner_, Profile_, Visit, this, &Deadline_, mode);
            Result_.NativeCodeMayHaveRun = report.NativeCodeMayHaveRun;
            Result_.ExternalCodeMayHaveRun = report.ExternalCodeMayHaveRun;
            Result_.ExternalCleanupUnconfirmed = report.ExternalCleanupUnconfirmed;
            if (report.Failure != EDiscoveryError::None)
                Result_.Fail(DiscoveryCode(report.Failure), EPhase::Activation);
            Result_.DeadlineExpired |= report.DeadlineExpired;
            if (report.Cleanup || report.UnconfirmedActivationCleanup ||
                report.ExternalCleanupUnconfirmed)
            {
                Result_.Cleanup = ECleanup::Unconfirmed;
                Result_.Fail(ECode::CleanupFailed, EPhase::Cleanup);
            }
            else if (report.NativeCodeMayHaveRun || report.ExternalCodeMayHaveRun)
                Result_.Cleanup = ECleanup::Complete;
            if (Result_.Code == ECode::Ok && !Result_.Output)
                Result_.Fail(ECode::InternalError, EPhase::Validation);
            return Result_;
        }

    private:
        static bool Visit(Discovery& session, void* context)
        {
            auto& call = *static_cast<Invocation*>(context);
            if (session.Busy_ || &session.Profile_ != &call.Profile_ ||
                call.Owner_.State_ != EEnvironmentState::Discovering)
                return false;
            if (!call.Result_.CheckDeadline(call.Deadline_, EPhase::Admission))
                return true;
            std::optional<extension::ContributionLease> lease;
            process::ExternalSession* external = nullptr;
            std::optional<contributions::ContributionView> view;
            if (call.External_)
            {
                for (std::size_t i = 0; i < session.Profile_.External.size(); ++i)
                    if (&session.Profile_.External[i] == call.External_)
                        external = session.External_[i].get();
                if (!external)
                    return false;
                for (const auto& entry : external->Entries())
                    if (entry.Contribution.Descriptor().Id() == call.Offer_->Id &&
                        information::VersionsEqual(entry.Contribution.Descriptor().Version(),
                                                   call.Offer_->Version))
                        view = entry.Contribution;
            }
            else
            {
                auto acquired = session.Acquire(call.Offer_->Id, call.Offer_->Version);
                if (!acquired)
                    return false;
                lease.emplace(std::move(*acquired));
                view = lease->View();
            }
            if (!view)
                return false;
            session.Busy_ = true;
            call.Owner_.State_ = EEnvironmentState::Invoking;
            const Environment::SCallCleanup restore{call.Owner_, EEnvironmentState::Discovering};
            try
            {
                call.Dispatch(session.Publication_ ? &*session.Publication_ : nullptr,
                              external, *view);
            }
            catch (const std::bad_alloc&)
            {
                call.Result_.Fail(ECode::LimitExceeded, EPhase::Admission);
            }
            catch (...)
            {
                call.Result_.Fail(ECode::InternalError, EPhase::Admission);
            }
            call.Result_.CheckDeadline(call.Deadline_, EPhase::Validation);
            return true;
        }

        // Re-evaluate the deployment policy inside NativePublication after its
        // trust check. The unwrapped policy remains available for cleanup.
        static bool Authorize(const extension::ExtensionMetadata& metadata, void* context) noexcept
        {
            auto& call = *static_cast<Invocation*>(context);
            const auto policy = call.Profile_.Admission;
            const auto invoke = call.Profile_.Invocation;
            const auto inTime = [&]()
            { return call.Result_.CheckDeadline(call.Deadline_, EPhase::Admission); };
            return inTime() && call.Module_->Declaration.Matches(metadata) &&
                   policy.Authorize(metadata, policy.Context) && inTime() &&
                   invoke.Admit(*call.Offer_, call.Request_.Input, invoke.Context) && inTime();
        }

        static bool AuthorizeExternal(const process::ExternalProcess& child,
                                      const information::ExtensionId& origin,
                                      const contributions::ContributionDescriptor* contribution,
                                      process::ESessionAdmissionPhase phase,
                                      void* context) noexcept
        {
            auto& call = *static_cast<Invocation*>(context);
            const auto policy = call.External_->Session;
            if (!call.Result_.CheckDeadline(call.Deadline_, EPhase::Admission) ||
                !policy.Authorize ||
                !policy.Authorize(child, origin, contribution, phase, policy.Context))
                return false;
            if (phase == process::ESessionAdmissionPhase::Invocation &&
                !call.Profile_.Invocation.Admit(*call.Offer_, call.Request_.Input,
                                                call.Profile_.Invocation.Context))
                return false;
            return call.Result_.CheckDeadline(call.Deadline_, EPhase::Admission);
        }

        void Protected(extension::NativePublication* publication,
                       process::ExternalSession* external, const Binding& binding, Inputs inputs)
        {
            const auto policy = Profile_.Invocation;
            const auto& declarations = *Offer_->Contract.Declarations();
            const contract::ContractProperty* effect = nullptr;
            const contract::ContractProperty* requirement = nullptr;
            for (const auto& property : declarations.Properties())
            {
                if (property.Kind() == contract::EContractPropertyKind::Effect)
                    effect = &property;
                if (property.Kind() == contract::EContractPropertyKind::AuthorityRequirement)
                {
                    if (requirement)
                        return Result_.Fail(ECode::Incompatible, EPhase::Admission);
                    requirement = &property;
                }
            }
            if (!effect || !requirement || !policy.Approve || !policy.Perform)
                return Result_.Fail(ECode::Denied, EPhase::Admission);
            auto operation =
                authority::ProtectedOperation::Create<STarget, std::uint64_t, std::uint64_t,
                                                      CheckTarget, Perform>(
                    std::cref(declarations), std::cref(*effect),
                    information::Value::Make<STarget>(
                        STarget{*Offer_, Profile_.Invocation, Result_, Deadline_}));
            if (!operation)
                return Result_.Fail(ECode::Incompatible, EPhase::Admission);
            const std::array requirements{std::cref(*requirement)};
            const std::array mappings{
                authority::SEffectBinding{std::ref(*operation), requirements}};
            const auto effects =
                authority::EffectBindings::Create(binding.Contribution(), mappings);
            if (!effects || !effects->CheckBinding(binding))
                return Result_.Fail(ECode::Incompatible, EPhase::Admission);
            if (!Result_.CheckDeadline(Deadline_, EPhase::Admission))
                return;
            auto approved = policy.Approve(*Offer_, *operation, *requirement, policy.Context);
            if (!approved)
                return Result_.Fail(ECode::Denied, EPhase::Admission);
            approved->ExpiresAt = std::min(approved->ExpiresAt, Deadline_.End);
            if (!Result_.CheckDeadline(Deadline_, EPhase::Admission))
                return;
            if (!Owner_.Issue(*effects, *approved))
                return Result_.Fail(ECode::Denied, EPhase::Admission);
            // Retire the grant before destroying the exact operation it borrows.
            const Environment::SCallCleanup retire{Owner_, EEnvironmentState::Invoking};
            const std::array scope{std::cref(Owner_.ActiveAuthority_->Grant)};
            if (external)
                ConsumeExternal(external->InvokeProtected(
                    binding, inputs, {AuthorizeExternal, this}, *effects, scope,
                    {AdmitProtected, nullptr, {true}}, {{}, Deadline_.End}));
            else
                Consume(publication->InvokeProtected(
                    binding, inputs, Module_->Evidence, Profile_.Trust, {Authorize, this},
                    *effects, scope, {AdmitProtected, nullptr, {true}}));
        }

        void Dispatch(extension::NativePublication* publication,
                      process::ExternalSession* external, contributions::ContributionView view)
        {
            const auto contract = Offer_->Contract;
            const auto binding = Binding::Create(contract, view);
            if (!binding || !CheckSelectedBinding({Module_, Offer_, External_}, *binding) ||
                (bool(publication) == false && !external))
                return Result_.Fail(ECode::Incompatible, EPhase::Admission);
            const auto value = information::SemanticValueView::Bind(
                *contract.Signature().Inputs().front().Representation(),
                information::ValueView::Borrow(Request_.Input));
            if (!value)
                return Result_.Fail(ECode::InvalidRequest, EPhase::Admission);
            const std::array inputs{contract::SNamedArgument{"input", *value}};
            if (!contract::CheckInputs(contract.Signature(), inputs, {true}))
                return Result_.Fail(ECode::InvalidRequest, EPhase::Admission);
            if (!Result_.CheckDeadline(Deadline_, EPhase::Admission))
                return;
            if (contract::detail::ClassifyScalarProfile(contract) == Profile::ProtectedScalar)
                return Protected(publication, external, *binding, inputs);
            if (external)
                ConsumeExternal(external->Invoke(*binding, inputs, {AuthorizeExternal, this},
                                                 {Admit, nullptr, {true}}, {{}, Deadline_.End}));
            else
                Consume(publication->Invoke(*binding, inputs, Module_->Evidence, Profile_.Trust,
                                            {Authorize, this}, {Admit, nullptr, {true}}));
        }

        void ConsumeExternal(const process::ExternalInvocationResult& result)
        {
            using enum process::EExternalOutcome;
            const auto outcome = result ? ConfirmedSuccess : result.error().Outcome;
            switch (outcome)
            {
            case NotDispatched:
                ++Result_.External.NotDispatched;
                break;
            case ConfirmedFailure:
                ++Result_.External.ConfirmedFailure;
                break;
            case ConfirmedSuccess:
                ++Result_.External.ConfirmedSuccess;
                break;
            case Indeterminate:
                ++Result_.External.Indeterminate;
                break;
            }
            if (!result)
            {
                const auto& failure = result.error().Failure;
                if (failure.Error == std::errc::timed_out)
                {
                    Result_.DeadlineExpired = true;
                    return Result_.Fail(ECode::DeadlineExceeded, EPhase::Execution);
                }
                if (failure.Error == std::errc::not_enough_memory)
                    return Result_.Fail(ECode::LimitExceeded, EPhase::Execution);
                if (outcome == NotDispatched)
                    return Result_.Fail(failure.Phase == invocation::EInvocationPhase::BeforeExecution
                                            ? ECode::InvalidRequest
                                            : ECode::Denied,
                                        EPhase::Admission);
                if (outcome == ConfirmedSuccess)
                    return Result_.Fail(ECode::InvalidOutput, EPhase::Validation);
                return Result_.Fail(ECode::InvocationFailed, EPhase::Execution);
            }
            const auto* output = result->Find("output");
            const auto* scalar =
                output ? output->Value.NativeView().TryGet<std::uint64_t>() : nullptr;
            if (!scalar)
                return Result_.Fail(ECode::InvalidOutput, EPhase::Validation);
            Result_.Output = *scalar;
        }

        void Consume(const extension::NativeInvocationResult& result)
        {
            Result_.ProducerCalled = result.has_value() || result.error().ProducerCalled;
            if (!result)
            {
                const auto& failure = result.error();
                const auto phase = failure.Failure.Phase;
                if (!failure.ProducerCalled)
                {
                    if (phase == invocation::EInvocationPhase::BeforeExecution)
                        return Result_.Fail(ECode::InvalidRequest, EPhase::Admission);
                    return Result_.Fail(failure.Failure.Error == std::errc::not_enough_memory
                                            ? ECode::LimitExceeded
                                            : ECode::Denied,
                                        EPhase::Admission);
                }
                if (!failure.HostException &&
                    (phase == invocation::EInvocationPhase::OutputConstruction ||
                     phase == invocation::EInvocationPhase::AfterExecution ||
                     (failure.Status == UE_ABI_OK &&
                      failure.Failure.Error == std::errc::protocol_error)))
                    return Result_.Fail(ECode::InvalidOutput, EPhase::Validation);
                return Result_.Fail(ECode::InvocationFailed, EPhase::Execution);
            }
            const auto* output = result->Find("output");
            const auto* scalar =
                output ? output->Value.NativeView().TryGet<std::uint64_t>() : nullptr;
            if (!scalar)
                return Result_.Fail(ECode::InvalidOutput, EPhase::Validation);
            Result_.Output = *scalar;
        }

        Environment& Owner_;
        const SProfile& Profile_;
        const SRequest& Request_;
        SDeadline Deadline_;
        EOutcomeSchema Schema_;
        SOutcome Result_{ECode::Ok, EPhase::Complete};
        const SOffer* Offer_ = nullptr;
        const SModule* Module_ = nullptr;
        const SExternalSource* External_ = nullptr;
    };

    SOutcome InvokeRequest(Environment& environment, const SProfile& profile,
                           const SRequest& request, SDeadline deadline,
                           EOutcomeSchema schema) noexcept
    {
        try
        {
            return Invocation{environment, profile, request, deadline, schema}.Run();
        }
        catch (const std::bad_alloc&)
        {
            return {ECode::LimitExceeded, EPhase::Selection};
        }
        catch (...)
        {
            return {ECode::InternalError, EPhase::Selection};
        }
    }
} // namespace ue::host
