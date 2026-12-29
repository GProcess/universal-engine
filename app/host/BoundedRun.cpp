#include "BoundedRun.hpp"

#include <algorithm>
#include <new>

namespace ue::host
{
    namespace
    {
        namespace io = interop;
        using process::EExternalOutcome;

        void ObserveError(SBoundedOutcome& result, std::error_code error, ECode fallback,
                          EPhase phase) noexcept
        {
            result.Cancelled |= error == std::errc::operation_canceled;
            result.DeadlineExpired |= error == std::errc::timed_out;
            auto code = fallback;
            if (error == std::errc::permission_denied)
                code = ECode::Denied;
            else if (error == std::errc::timed_out)
                code = ECode::DeadlineExceeded;
            else if (error == std::errc::not_enough_memory || error == std::errc::value_too_large ||
                     error == std::errc::message_size || error == std::errc::file_too_large)
                code = ECode::LimitExceeded;
            else if (error == std::errc::protocol_not_supported ||
                     error == std::errc::operation_not_supported)
                code = ECode::Incompatible;
            result.Fail(code, phase);
        }

        bool InTime(SBoundedOutcome& result, SDeadline deadline, std::stop_token stop,
                    EPhase phase) noexcept
        {
            if (stop.stop_requested())
            {
                result.Cancelled = true;
                result.Fail(ECode::InvocationFailed, phase);
            }
            if (deadline.Expired())
            {
                result.DeadlineExpired = true;
                result.Fail(ECode::DeadlineExceeded, phase);
            }
            return !result.Cancelled && !result.DeadlineExpired;
        }

        bool Approved(const SBoundedProfile& profile, const SBoundedPlan* plan,
                      const SBoundedLeaf& leaf) noexcept
        {
            const auto& policy = profile.Authority;
            if (!policy.Command || !policy.Command(plan != nullptr, policy.Context) ||
                (plan && (!policy.Plan || !policy.Plan(*plan, policy.Context))))
                return false;
            if (leaf.Offer)
                return policy.Offer && policy.Offer(*leaf.Member, *leaf.Offer, policy.Context);
            return policy.Adapter && policy.Adapter(*leaf.Adapter, policy.Context);
        }

        bool HasPolicies(const SBoundedMember& member) noexcept
        {
            if (member.Native)
                return member.Native->Acquire && member.Native->Release &&
                       member.Native->Policy.Authorize;
            const auto launch = member.External ? member.External->Process : member.Wasm->Process;
            const auto transfer =
                member.External ? member.External->Transfer : member.Wasm->Transfer;
            return launch.Trust && launch.Environment && launch.Authorize && transfer.Authorize &&
                   (member.External ? bool(member.External->Policy.Authorize)
                                    : bool(member.Wasm->Authority.Approve));
        }

        struct SStagedMember
        {
            const SBoundedMember* Member = nullptr;
            bool NativeAcquired = false;
            std::unique_ptr<io::NativeExchange> Native;
            std::unique_ptr<io::ExternalExchange> External;
            std::unique_ptr<io::WasmExchange> Wasm;

            bool Supports(const io::SExchange& offer) const noexcept
            {
                if (Native)
                    return Native->Supports(offer);
                if (External)
                    return External->Supports(offer);
                return Wasm && Wasm->Supports(offer);
            }

            bool Close() noexcept
            {
                bool closed = true;
                if (Wasm)
                {
                    closed = Wasm->Close().has_value();
                    Wasm.reset();
                }
                if (External)
                {
                    closed = External->Close().has_value() && closed;
                    External.reset();
                }
                Native.reset();
                if (NativeAcquired)
                {
                    closed = Member->Native->Release(Member->Native->Context).has_value() && closed;
                    NativeAcquired = false;
                }
                return closed;
            }
        };

        void ObserveOpen(SBoundedOutcome& result,
                         const process::SSessionOpenFailure& failure) noexcept
        {
            result.ExternalCodeMayHaveRun |= failure.NativeCodeMayHaveRun;
            if (failure.CleanupError)
                result.Cleanup = ECleanup::Unconfirmed;
            ObserveError(result, failure.Error, ECode::ActivationFailed, EPhase::Activation);
        }

        bool Stage(SStagedMember& slot, SBoundedOutcome& result,
                   process::SInteractionControl control)
        {
            const auto& member = *slot.Member;
            if (member.Native)
            {
                const auto& source = *member.Native;
                // Acquire may enter trusted module code. This is conservative.
                result.NativeCodeMayHaveRun = true;
                auto acquired = source.Acquire(source.Context);
                if (!acquired)
                {
                    ObserveError(result, acquired.error(), ECode::ActivationFailed,
                                 EPhase::Activation);
                    return false;
                }
                slot.NativeAcquired = true;
                auto opened =
                    io::NativeExchange::Open(std::move(*acquired), member.Offers, source.Policy);
                if (!opened)
                {
                    ObserveError(result, opened.error(), ECode::ActivationFailed,
                                 EPhase::Activation);
                    return false;
                }
                slot.Native = std::move(*opened);
            }
            else if (member.External)
            {
                const auto& source = *member.External;
                auto prepared =
                    process::PreparedProcess::Prepare(*source.Specification, source.Process);
                if (!prepared)
                {
                    ObserveError(result, prepared.error(), ECode::ActivationFailed,
                                 EPhase::Activation);
                    return false;
                }
                auto opened = io::ExternalExchange::Open(std::move(*prepared), source.Origin,
                                                         member.Offers, source.Process,
                                                         source.Transfer, source.Policy, control);
                if (!opened)
                {
                    ObserveOpen(result, opened.error());
                    return false;
                }
                result.ExternalCodeMayHaveRun = true;
                slot.External = std::move(*opened);
            }
            else
            {
                const auto& source = *member.Wasm;
                auto opened = io::WasmExchange::Open(*source.Deployment, member.Offers.front(),
                                                     source.Authority, source.Process,
                                                     source.Transfer, control);
                if (!opened)
                {
                    ObserveOpen(result, opened.error());
                    return false;
                }
                result.ExternalCodeMayHaveRun = true;
                slot.Wasm = std::move(*opened);
            }
            return true;
        }

        void ObserveExternalResult(SBoundedOutcome& result, EExternalOutcome outcome) noexcept
        {
            switch (outcome)
            {
            case EExternalOutcome::NotDispatched:
                ++result.External.NotDispatched;
                break;
            case EExternalOutcome::ConfirmedFailure:
                ++result.External.ConfirmedFailure;
                break;
            case EExternalOutcome::ConfirmedSuccess:
                ++result.External.ConfirmedSuccess;
                break;
            case EExternalOutcome::Indeterminate:
                ++result.External.Indeterminate;
                break;
            }
        }

        TResult<std::size_t> Invoke(const SBoundedLeaf& leaf, SStagedMember* member,
                                    std::span<const std::byte> input, std::span<std::byte> output,
                                    SBoundedOutcome& result, process::SInteractionControl control)
        {
            if (leaf.Adapter)
            {
                const auto frame = io::InspectValue(input, leaf.Input());
                if (!frame)
                    return std::unexpected(frame.error());
                constexpr information::SConversionPolicy policy{false, true, true, true};
                return io::AdaptValue(*frame, std::span{leaf.Adapter, 1}, leaf.Adapter->Selection,
                                      output, policy);
            }
            if (member->Native)
            {
                const auto call =
                    member->Native->Invoke(*leaf.Offer, input, output, leaf.Member->Native->Policy);
                if (!call)
                {
                    if (call.error().Called)
                        ++result.NativeCalls;
                    return std::unexpected(call.error().Error);
                }
                ++result.NativeCalls;
                return *call;
            }
            const auto call = member->External
                                  ? member->External->Invoke(*leaf.Offer, input, output,
                                                             leaf.Member->External->Policy, control)
                                  : member->Wasm->Invoke(input, output, control);
            if (!call)
            {
                ObserveExternalResult(result, call.error().Outcome);
                if (call.error().Outcome == EExternalOutcome::ConfirmedSuccess)
                    result.Fail(ECode::InvalidOutput, EPhase::Validation);
                return std::unexpected(call.error().Error);
            }
            ObserveExternalResult(result, EExternalOutcome::ConfirmedSuccess);
            return *call;
        }
    } // namespace

    SBoundedOutcome RunBounded(const SBoundedProfile& profile, const SBoundedSelection& selection,
                               const SBoundedPlan* plan, SBoundedInput& value, SDeadline deadline,
                               std::stop_token stop) noexcept
    {
        SBoundedOutcome result;
        if (!selection.Count || selection.Count > MaximumBoundedOperations ||
            selection.MemberCount > selection.Count)
        {
            result.Fail(ECode::InvalidRequest, EPhase::Selection);
            value.Size = 0;
            return result;
        }
        const auto steps = selection.Steps();
        result.StructurallyValid = true;
        if (!InTime(result, deadline, stop, EPhase::Request) ||
            !io::InspectValue(value.Frame(), steps.front().Input()))
        {
            result.Fail(ECode::InvalidRequest, EPhase::Request);
            value.Size = 0;
            return result;
        }
        for (std::size_t index = 0; index < steps.size(); ++index)
        {
            const auto& step = steps[index];
            if (!InTime(result, deadline, stop, EPhase::Admission) ||
                !Approved(profile, plan, step) || (step.Member && !HasPolicies(*step.Member)))
            {
                result.Fail(ECode::Denied, EPhase::Admission);
                result.FailurePosition = index;
                value.Size = 0;
                return result;
            }
        }

        std::array<SStagedMember, MaximumBoundedOperations> staged{};
        std::size_t stagedCount = 0;
        const process::SInteractionControl control{stop, deadline.End};
        SBoundedInput scratch;
        SBoundedInput* current = &value;
        SBoundedInput* next = &scratch;
        BoundedTraffic traffic;
        bool staging = true;
        try
        {
            for (const auto* member : selection.Required())
            {
                const auto first = std::ranges::find_if(steps, [&](const SBoundedLeaf& step)
                                                        { return step.Member == member; });
                result.FailurePosition = static_cast<std::size_t>(first - steps.begin());
                if (first == steps.end())
                {
                    result.Fail(ECode::InternalError, EPhase::Selection);
                    break;
                }
                if (!InTime(result, deadline, stop, EPhase::Activation) ||
                    !Approved(profile, plan, *first) ||
                    !InTime(result, deadline, stop, EPhase::Activation))
                {
                    result.Fail(ECode::Denied, EPhase::Admission);
                    break;
                }
                auto& slot = staged[stagedCount++];
                slot.Member = member;
                try
                {
                    if (!Stage(slot, result, control))
                        break;
                }
                catch (...)
                {
                    if (!member->Native)
                    {
                        result.ExternalCodeMayHaveRun = true;
                        result.Cleanup = ECleanup::Unconfirmed;
                    }
                    throw;
                }
                for (const auto& step : steps)
                    if (step.Member == member && !slot.Supports(*step.Offer))
                    {
                        result.Fail(ECode::Incompatible, EPhase::Activation);
                        break;
                    }
                if (result.Code != ECode::Ok || !InTime(result, deadline, stop, EPhase::Activation))
                    break;
            }
            staging = false;
            for (std::size_t index = 0; result.Code == ECode::Ok && index < steps.size(); ++index)
            {
                result.FailurePosition = index;
                const auto& step = steps[index];
                if (!InTime(result, deadline, stop, EPhase::Execution) ||
                    !Approved(profile, plan, step) ||
                    !InTime(result, deadline, stop, EPhase::Execution))
                {
                    result.Fail(ECode::Denied, EPhase::Admission);
                    break;
                }
                SStagedMember* member = nullptr;
                if (step.Member)
                {
                    for (std::size_t slot = 0; slot < stagedCount; ++slot)
                        if (staged[slot].Member == step.Member)
                            member = &staged[slot];
                    if (!member || !member->Supports(*step.Offer))
                    {
                        result.Fail(ECode::Incompatible, EPhase::Execution);
                        break;
                    }
                }
                TResult<std::size_t> output;
                try
                {
                    output = Invoke(step, member, current->Frame(), next->Bytes, result, control);
                }
                catch (...)
                {
                    if (member && (member->External || member->Wasm))
                        ObserveExternalResult(result, EExternalOutcome::Indeterminate);
                    throw;
                }
                if (!output)
                {
                    ObserveError(result, output.error(), ECode::InvocationFailed,
                                 EPhase::Execution);
                    break;
                }
                if (!*output || *output > next->Bytes.size())
                {
                    result.Fail(ECode::InvalidOutput, EPhase::Validation);
                    break;
                }
                next->Size = *output;
                if (!io::InspectValue(next->Frame(), step.Output()))
                {
                    result.Fail(ECode::InvalidOutput, EPhase::Validation);
                    break;
                }
                if (!traffic.Charge(current->Size, next->Size))
                {
                    result.Fail(ECode::LimitExceeded, EPhase::Validation);
                    break;
                }
                result.TrafficBytes = traffic.Bytes();
                ++result.Completed;
                std::swap(current, next);
                if (!InTime(result, deadline, stop, EPhase::Execution) ||
                    !Approved(profile, plan, step))
                {
                    result.Fail(ECode::Denied, EPhase::Admission);
                    break;
                }
            }
        }
        catch (const std::bad_alloc&)
        {
            result.Fail(ECode::LimitExceeded, staging ? EPhase::Activation : EPhase::Execution);
        }
        catch (...)
        {
            result.Fail(ECode::InternalError, staging ? EPhase::Activation : EPhase::Execution);
        }

        if (stagedCount && result.Cleanup != ECleanup::Unconfirmed)
            result.Cleanup = ECleanup::Complete;
        while (stagedCount)
            if (!staged[--stagedCount].Close())
            {
                result.Cleanup = ECleanup::Unconfirmed;
                result.Fail(ECode::CleanupFailed, EPhase::Cleanup);
            }
        if (result.Cleanup == ECleanup::Unconfirmed)
            result.Fail(ECode::CleanupFailed, EPhase::Cleanup);

        if (result.Code == ECode::Ok)
        {
            for (const auto& step : steps)
                if (!Approved(profile, plan, step))
                {
                    result.Fail(ECode::Denied, EPhase::Admission);
                    break;
                }
            static_cast<void>(InTime(result, deadline, stop, EPhase::Cleanup));
        }
        if (result.Code == ECode::Ok && result.Completed == steps.size())
        {
            if (current != &value)
            {
                std::ranges::copy(current->Frame(), value.Bytes.begin());
                value.Size = current->Size;
            }
            result.HasOutput = true;
            result.FailurePosition.reset();
        }
        else
        {
            result.Fail(ECode::InternalError, EPhase::Complete);
            value.Size = 0;
        }
        return result;
    }
} // namespace ue::host
