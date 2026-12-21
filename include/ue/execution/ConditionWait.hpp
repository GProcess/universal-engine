#pragma once

#include <ue/execution/Temporal.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <concepts>
#include <condition_variable>
#include <expected>
#include <functional>
#include <mutex>
#include <new>
#include <stop_token>
#include <system_error>

namespace ue::execution
{
    template <typename T>
    concept CConditionPredicate = requires(T& predicate) {
        { std::invoke(predicate) } noexcept -> std::same_as<bool>;
    };

    // Caller owns the mutex, condition and predicate state. The calling
    // thread must own the lock; all predicate state uses the same mutex.
    // The predicate must not block, re-lock the mutex or invalidate state.
    // A successful return is an observation under lock, not a consumed item.
    template <CConditionPredicate TPredicate>
    [[nodiscard]] TResult<void> WaitForCondition(std::condition_variable_any& condition,
                                                std::unique_lock<std::mutex>& lock,
                                                std::stop_token token,
                                                const OptionalDeadline& deadline,
                                                TPredicate&& predicate)
    {
        if (lock.mutex() == nullptr || !lock.owns_lock())
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        const auto ready = [&predicate]() noexcept { return std::invoke(predicate); };
        if (ready())
        {
            return {};
        }
        if (token.stop_requested())
        {
            return std::unexpected(std::make_error_code(std::errc::operation_canceled));
        }
        if (IsExpired(deadline, MonotonicClock::now()))
        {
            return std::unexpected(std::make_error_code(std::errc::timed_out));
        }

        try
        {
            const bool satisfied = deadline ? condition.wait_until(lock, token, *deadline, ready)
                                            : condition.wait(lock, token, ready);
            if (satisfied)
            {
                return {};
            }
            if (token.stop_requested())
            {
                return std::unexpected(std::make_error_code(std::errc::operation_canceled));
            }
            if (deadline)
            {
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            }
            // An unbounded stop-aware predicate wait cannot otherwise finish.
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }
        catch (const std::system_error& error)
        {
            return std::unexpected(error.code());
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }
} // namespace ue::execution
