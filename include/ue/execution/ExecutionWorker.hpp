#pragma once

#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <concepts>
#include <expected>
#include <functional>
#include <new>
#include <stop_token>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>

namespace ue::execution
{
    template <typename T>
    concept CExecutionCallable = requires { sizeof(std::decay_t<T>); } &&
                                 std::is_nothrow_constructible_v<std::decay_t<T>, T&&> &&
                                 std::is_nothrow_move_constructible_v<std::decay_t<T>> &&
                                 std::is_nothrow_destructible_v<std::decay_t<T>> &&
                                 requires(std::decay_t<T>& work, std::stop_token token) {
                                     {
                                         std::invoke(work, std::move(token))
                                     } noexcept -> std::same_as<void>;
                                 };

    // Optional native thread owner. Do not concurrently mutate or destroy it.
    // The owner must outlive its own worker, and must not be destroyed by it.
    // Destruction may block indefinitely if the callable does not return.
    class ExecutionWorker final
    {
    public:
        ExecutionWorker() noexcept = default;
        ExecutionWorker(const ExecutionWorker&) = delete;
        ExecutionWorker& operator=(const ExecutionWorker&) = delete;
        ExecutionWorker(ExecutionWorker&&) noexcept = default;
        ExecutionWorker& operator=(ExecutionWorker&&) = delete;

        // The callable may run before Start returns. A failed launch does not
        // restore a moved callable. No implicit business result or authority.
        template <CExecutionCallable TCallable>
        [[nodiscard]] static TResult<ExecutionWorker> Start(TCallable&& callable) noexcept
        {
            try
            {
                auto entry = [work = std::decay_t<TCallable>(std::forward<TCallable>(callable))](
                                 std::stop_token token) mutable noexcept
                { std::invoke(work, std::move(token)); };
                return ExecutionWorker{std::jthread{std::move(entry)}};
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

        [[nodiscard]] bool IsJoinable() const noexcept
        {
            return Thread_.joinable();
        }

        // An empty or joined owner exposes no new token. Previously copied
        // tokens retain their ordinary standard-library stop-state semantics.
        [[nodiscard]] std::stop_token GetToken() const noexcept
        {
            return IsJoinable() ? Thread_.get_stop_token() : std::stop_token{};
        }

        [[nodiscard]] TResult<bool> RequestStop() noexcept
        {
            if (!IsJoinable())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            return Thread_.request_stop();
        }

        // Successful join observes actual native termination and establishes
        // visibility. It does not request stop or record a business outcome.
        [[nodiscard]] TResult<void> Join() noexcept
        {
            if (!IsJoinable())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            try
            {
                Thread_.join();
                return {};
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

    private:
        explicit ExecutionWorker(std::jthread&& thread) noexcept : Thread_(std::move(thread))
        {
        }

        // The standard destructor requests stop and joins if joinable.
        std::jthread Thread_;
    };
} // namespace ue::execution
