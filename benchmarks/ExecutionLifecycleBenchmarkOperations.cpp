#include "ExecutionLifecycleBenchmarkOperations.hpp"

#include <ue/execution/ExecutionLifecycle.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <expected>

namespace ue::benchmarks
{
    namespace
    {
        using execution::EExecutionState;
        using execution::ExecutionLifecycle;
        using EState = EExecutionState;
        using EOperation = ELifecycleOperation;

        TResult<void> ApplyNative(EState& state, EOperation operation) noexcept
        {
            switch (operation)
            {
            case EOperation::Accept:
                if (state == EState::Requested)
                {
                    state = EState::Accepted;
                    return {};
                }
                break;
            case EOperation::Reject:
                if (state == EState::Requested)
                {
                    state = EState::Rejected;
                    return {};
                }
                break;
            case EOperation::MarkPending:
                if (state == EState::Accepted)
                {
                    state = EState::Pending;
                    return {};
                }
                break;
            case EOperation::Start:
                if (state == EState::Accepted || state == EState::Pending)
                {
                    state = EState::Running;
                    return {};
                }
                break;
            case EOperation::Terminate:
                if (state == EState::Accepted || state == EState::Pending ||
                    state == EState::Running)
                {
                    state = EState::Terminated;
                    return {};
                }
                break;
            }

            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        TResult<void> ApplyTracked(ExecutionLifecycle& lifecycle, EOperation operation) noexcept
        {
            switch (operation)
            {
            case EOperation::Accept:
                return lifecycle.Accept();
            case EOperation::Reject:
                return lifecycle.Reject();
            case EOperation::MarkPending:
                return lifecycle.MarkPending();
            case EOperation::Start:
                return lifecycle.Start();
            case EOperation::Terminate:
                return lifecycle.Terminate();
            }

            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        bool AppendObservation(std::uint64_t& signature, EState state, bool terminal,
                               const TResult<void>& result) noexcept
        {
            if (!result && result.error() != make_error_code(EErrorCode::InvalidState))
            {
                return false;
            }

            const auto event = (static_cast<std::uint64_t>(state) + 1U) * 4U +
                               (result.has_value() ? 1U : 0U) + (terminal ? 2U : 0U);

            signature = (signature << 5U) | event;
            return true;
        }
    } // namespace

    std::uint64_t RunNativeLifecycle(TLifecycleSequence operations) noexcept
    {
        EState state = EState::Requested;
        std::uint64_t signature = 0;

        for (const auto operation : operations)
        {
            const auto result = ApplyNative(state, operation);
            const bool terminal = state == EState::Rejected || state == EState::Terminated;

            if (!AppendObservation(signature, state, terminal, result))
            {
                return 0;
            }
        }

        return signature;
    }

    std::uint64_t RunTrackedLifecycle(TLifecycleSequence operations) noexcept
    {
        ExecutionLifecycle lifecycle;
        std::uint64_t signature = 0;

        for (const auto operation : operations)
        {
            const auto result = ApplyTracked(lifecycle, operation);

            if (!AppendObservation(signature, lifecycle.State(), lifecycle.IsTerminal(), result))
            {
                return 0;
            }
        }

        return signature;
    }
} // namespace ue::benchmarks
