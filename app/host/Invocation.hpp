#pragma once

#include "Request.hpp"

#include <chrono>
#include <cstddef>
#include <optional>

namespace ue::host
{
    class Environment;
    struct SProfile;
    using Clock = std::chrono::steady_clock;

    struct SDeadline
    {
        Clock::time_point End;
        Clock::time_point (*Now)() noexcept = Clock::now;
        [[nodiscard]] bool Expired() const noexcept
        {
            return Now() >= End;
        }
    };

    enum class ECode
    {
        Ok,
        InvalidArguments,
        InvalidConfig,
        InvalidRequest,
        NotFound,
        Ambiguous,
        Incompatible,
        Denied,
        LimitExceeded,
        DeadlineExceeded,
        ActivationFailed,
        InvocationFailed,
        InvalidOutput,
        CleanupFailed,
        IoError,
        InternalError
    };
    enum class EPhase
    {
        Command,
        Config,
        Request,
        Selection,
        Activation,
        Admission,
        Execution,
        Validation,
        Cleanup,
        Complete
    };
    enum class EEffect
    {
        None,
        Entered,
        Completed,
        Unknown
    };
    enum class ECleanup
    {
        NotNeeded,
        Complete,
        Unconfirmed
    };

    enum class EOutcomeSchema
    {
        Native = 1,
        Transport = 2
    };

    // Counts describe the transport observation, not remote callback entry.
    struct SExternalCounts
    {
        std::size_t NotDispatched = 0;
        std::size_t ConfirmedFailure = 0;
        std::size_t ConfirmedSuccess = 0;
        std::size_t Indeterminate = 0;
    };

    struct SOutcome
    {
        ECode Code;
        EPhase Phase;
        bool DeadlineExpired = false;
        bool NativeCodeMayHaveRun = false;
        bool ProducerCalled = false;
        EEffect ManagedEffect = EEffect::None;
        ECleanup Cleanup = ECleanup::NotNeeded;
        std::optional<std::uint64_t> Output = {};
        bool ExternalCodeMayHaveRun = false;
        bool ExternalCleanupUnconfirmed = false;
        SExternalCounts External = {};

        void Fail(ECode code, EPhase phase) noexcept
        {
            if (Code == ECode::Ok)
            {
                Code = code;
                Phase = phase;
                Output.reset();
            }
        }

        bool CheckDeadline(SDeadline deadline, EPhase phase) noexcept
        {
            if (!deadline.Expired())
                return true;
            DeadlineExpired = true;
            Fail(ECode::DeadlineExceeded, phase);
            return false;
        }
    };

    [[nodiscard]] SOutcome InvokeRequest(Environment& environment, const SProfile& profile,
                                         const SRequest& request, SDeadline deadline,
                                         EOutcomeSchema schema = EOutcomeSchema::Native) noexcept;
} // namespace ue::host
