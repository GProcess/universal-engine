#include "Discovery.hpp"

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

        ECode DiscoveryCode(EDiscoveryError failure) noexcept
        {
            using enum EDiscoveryError;
            switch (failure)
            {
            case None:
                return ECode::Ok;
            case Deadline:
                return ECode::DeadlineExceeded;
            case Resources:
            case Capacity:
                return ECode::LimitExceeded;
            case Trust:
                return ECode::Denied;
            case Inventory:
            case Incompatible:
            case Dependencies:
            case Verification:
                return ECode::Incompatible;
            case Observation:
                return ECode::InternalError;
            default:
                return ECode::ActivationFailed;
            }
        }
    } // namespace

    // One synchronous visitor. No borrowed view, operation, grant or producer
    // output crosses the discovery boundary.
    class Invocation final
    {
    public:
        Invocation(Environment& owner, const SProfile& profile, const SRequest& request,
                   SDeadline deadline) noexcept
            : Owner_(owner), Profile_(profile), Request_(request), Deadline_(deadline)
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
            for (const auto& module : Profile_.Modules)
                for (const auto& offer : module.Offers)
                {
                    if (offer.Id != Request_.Contribution ||
                        !information::VersionsEqual(offer.Version, Request_.ContributionVersion))
                        continue;
                    if (Offer_)
                        return {ECode::Ambiguous, EPhase::Selection};
                    Offer_ = &offer;
                    Module_ = &module;
                }
            if (!Offer_)
                return {ECode::NotFound, EPhase::Selection};
            const auto contract = Offer_->Contract;
            const auto& descriptor = contract.Signature().Descriptor();
            if (descriptor.Id() != Request_.Contract ||
                !information::VersionsEqual(descriptor.Version(), Request_.ContractVersion) ||
                contract::detail::ClassifyScalarProfile(contract) == Profile::Unsupported)
                return {ECode::Incompatible, EPhase::Selection};
            const auto matches = [&](contract::ContractView candidate)
            {
                if (!candidate.CheckAssociations())
                    return false;
                const auto& id = candidate.Signature().Descriptor();
                return id.Id() == descriptor.Id() &&
                       information::VersionsEqual(id.Version(), descriptor.Version());
            };
            if (std::ranges::count_if(Profile_.Contracts, matches) != 1)
                return {ECode::Ambiguous, EPhase::Selection};
            if (!Profile_.Invocation.Admit)
                return {ECode::Denied, EPhase::Admission};

            const auto report = Discovery::Run(Owner_, Profile_, Visit, this, &Deadline_);
            Result_.NativeCodeMayHaveRun = report.NativeCodeMayHaveRun;
            if (report.Failure != EDiscoveryError::None)
                Result_.Fail(DiscoveryCode(report.Failure), EPhase::Activation);
            Result_.DeadlineExpired |= report.DeadlineExpired;
            if (report.Cleanup || report.UnconfirmedActivationCleanup)
            {
                Result_.Cleanup = ECleanup::Unconfirmed;
                Result_.Fail(ECode::CleanupFailed, EPhase::Cleanup);
            }
            else if (report.NativeCodeMayHaveRun)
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
            auto lease = session.Acquire(call.Offer_->Id, call.Offer_->Version);
            if (!lease || !lease->View())
                return false;
            const auto view = *lease->View();
            if (view.Descriptor().Origin() != call.Module_->Declaration.Id() ||
                view.Descriptor().Kind() != call.Offer_->Kind)
                return false;
            session.Busy_ = true;
            call.Owner_.State_ = EEnvironmentState::Invoking;
            const Environment::SCallCleanup restore{call.Owner_, EEnvironmentState::Discovering};
            try
            {
                call.Dispatch(*session.Publication_, view);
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

        void Protected(extension::NativePublication& publication, const Binding& binding,
                       Inputs inputs)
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
            Consume(publication.InvokeProtected(binding, inputs, Module_->Evidence, Profile_.Trust,
                                                {Authorize, this}, *effects, scope,
                                                {AdmitProtected, nullptr, {true}}));
        }

        void Dispatch(extension::NativePublication& publication,
                      contributions::ContributionView view)
        {
            const auto contract = Offer_->Contract;
            const auto binding = Binding::Create(contract, view);
            if (!binding)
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
                return Protected(publication, *binding, inputs);
            Consume(publication.Invoke(*binding, inputs, Module_->Evidence, Profile_.Trust,
                                       {Authorize, this}, {Admit, nullptr, {true}}));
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
        SOutcome Result_{ECode::Ok, EPhase::Complete};
        const SOffer* Offer_ = nullptr;
        const SModule* Module_ = nullptr;
    };

    SOutcome InvokeRequest(Environment& environment, const SProfile& profile,
                           const SRequest& request, SDeadline deadline) noexcept
    {
        try
        {
            return Invocation{environment, profile, request, deadline}.Run();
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
