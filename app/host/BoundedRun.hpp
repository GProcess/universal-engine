#pragma once

#include "BoundedSelection.hpp"

#include <stop_token>

namespace ue::host
{
    struct SBoundedOutcome
    {
        ECode Code = ECode::Ok;
        EPhase Phase = EPhase::Complete;
        bool StructurallyValid = false;
        bool DeadlineExpired = false;
        bool Cancelled = false;
        bool NativeCodeMayHaveRun = false;
        bool ExternalCodeMayHaveRun = false;
        ECleanup Cleanup = ECleanup::NotNeeded;
        std::size_t NativeCalls = 0;
        SExternalCounts External;
        std::size_t Completed = 0;
        std::size_t TrafficBytes = 0;
        std::optional<std::size_t> FailurePosition;
        bool HasOutput = false;

        void Fail(ECode code, EPhase phase) noexcept
        {
            if (Code == ECode::Ok)
            {
                Code = code;
                Phase = phase;
            }
            HasOutput = false;
        }
    };

    // The owned request is one of two live frame slots. On failure clear
    // its published length; on success retain the final frame after cleanup.
    [[nodiscard]] SBoundedOutcome RunBounded(const SBoundedProfile& profile,
                                             const SBoundedSelection& selection,
                                             const SBoundedPlan* plan, SBoundedInput& value,
                                             SDeadline deadline,
                                             std::stop_token stop = {}) noexcept;
} // namespace ue::host
