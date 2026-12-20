#pragma once

#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <cstdint>
#include <expected>

namespace ue::execution
{
    enum class EExecutionState : std::uint8_t
    {
        Requested,
        Accepted,
        Pending,
        Running,
        Rejected,
        Terminated
    };

    // Records lifecycle facts; does not execute or own the underlying work.
    // Concurrent access involving a write requires external synchronization.
    class ExecutionLifecycle final
    {
    public:
        ExecutionLifecycle() noexcept = default;
        ExecutionLifecycle(const ExecutionLifecycle&) = delete;
        ExecutionLifecycle(ExecutionLifecycle&&) = delete;
        ExecutionLifecycle& operator=(const ExecutionLifecycle&) = delete;
        ExecutionLifecycle& operator=(ExecutionLifecycle&&) = delete;

        [[nodiscard]] EExecutionState State() const noexcept
        {
            return State_;
        }

        [[nodiscard]] bool IsTerminal() const noexcept
        {
            return State_ == EExecutionState::Rejected || State_ == EExecutionState::Terminated;
        }

        [[nodiscard]] TResult<void> Accept() noexcept
        {
            return ChangeFrom(EExecutionState::Requested, EExecutionState::Accepted);
        }

        [[nodiscard]] TResult<void> Reject() noexcept
        {
            return ChangeFrom(EExecutionState::Requested, EExecutionState::Rejected);
        }

        [[nodiscard]] TResult<void> MarkPending() noexcept
        {
            return ChangeFrom(EExecutionState::Accepted, EExecutionState::Pending);
        }

        [[nodiscard]] TResult<void> Start() noexcept
        {
            if (State_ != EExecutionState::Accepted && State_ != EExecutionState::Pending)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            State_ = EExecutionState::Running;
            return {};
        }

        // The responsible mechanism must establish the actual end of the work.
        // A cancellation request or expired wait alone is not sufficient.
        [[nodiscard]] TResult<void> Terminate() noexcept
        {
            if (State_ != EExecutionState::Accepted && State_ != EExecutionState::Pending &&
                State_ != EExecutionState::Running)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            State_ = EExecutionState::Terminated;
            return {};
        }

    private:
        [[nodiscard]] TResult<void> ChangeFrom(EExecutionState expected,
                                               EExecutionState next) noexcept
        {
            if (State_ != expected)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            State_ = next;
            return {};
        }

        EExecutionState State_ = EExecutionState::Requested;
    };
} // namespace ue::execution
