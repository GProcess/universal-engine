#pragma once

#include <ue/execution/Temporal.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <chrono>
#include <concepts>
#include <expected>
#include <future>
#include <new>
#include <optional>
#include <system_error>
#include <type_traits>
#include <utility>

namespace ue::execution
{
    namespace detail
    {
        template <typename T> inline constexpr bool IsUnexpected = false;
        template <typename T> inline constexpr bool IsUnexpected<std::unexpected<T>> = true;
    } // namespace detail

    template <typename T>
    concept CCompletionPayload =
        std::same_as<T, void> ||
        (requires { sizeof(T); } && std::is_object_v<T> && !std::is_array_v<T> &&
         std::same_as<T, std::remove_cv_t<T>> && !std::same_as<T, std::in_place_t> &&
         !std::same_as<T, std::unexpect_t> && !detail::IsUnexpected<T> &&
         std::is_nothrow_move_constructible_v<T> && std::is_nothrow_destructible_v<T>);

    template <CCompletionPayload T> struct TCompletionChannel;

    // Sole producer. Distinct producer and observer endpoints may be used on
    // different threads. Access to the same endpoint must not overlap.
    template <CCompletionPayload T> class TCompletionProducer final
    {
    public:
        TCompletionProducer() noexcept = default;
        TCompletionProducer(const TCompletionProducer&) = delete;
        TCompletionProducer& operator=(const TCompletionProducer&) = delete;

        TCompletionProducer(TCompletionProducer&& other) noexcept
            : Promise_(std::move(other.Promise_))
        {
            other.Promise_.reset();
        }

        TCompletionProducer& operator=(TCompletionProducer&& other) noexcept
        {
            if (this != &other)
            {
                Promise_ = std::move(other.Promise_);
                other.Promise_.reset();
            }
            return *this;
        }

        [[nodiscard]] bool IsValid() const noexcept
        {
            return Promise_.has_value();
        }

        template <typename U = T>
            requires std::same_as<U, T> && (!std::same_as<U, void>)
        [[nodiscard]] TResult<void> Publish(U&& value)
        {
            return PublishValue(std::move(value));
        }

        [[nodiscard]] TResult<void> Publish()
            requires std::same_as<T, void>
        {
            return PublishValue();
        }

    private:
        friend struct TCompletionChannel<T>;

        explicit TCompletionProducer(std::promise<T>&& promise) noexcept
            : Promise_(std::move(promise))
        {
        }

        template <typename... TArgs> TResult<void> PublishValue(TArgs&&... args)
        {
            if (!IsValid())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            try
            {
                Promise_->set_value(std::forward<TArgs>(args)...);
                Promise_.reset();
                return {};
            }
            catch (const std::future_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        std::optional<std::promise<T>> Promise_;
    };

    // Sole consuming observer. Readiness is not a guarantee of success or
    // termination: abandonment also makes the shared state ready.
    template <CCompletionPayload T> class TCompletionObserver final
    {
    public:
        TCompletionObserver() noexcept = default;
        TCompletionObserver(const TCompletionObserver&) = delete;
        TCompletionObserver& operator=(const TCompletionObserver&) = delete;
        TCompletionObserver(TCompletionObserver&&) noexcept = default;
        TCompletionObserver& operator=(TCompletionObserver&&) noexcept = default;

        [[nodiscard]] bool IsValid() const noexcept
        {
            return Future_.valid();
        }

        [[nodiscard]] TResult<bool> IsReady() const
        {
            if (!IsValid())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            try
            {
                return Future_.wait_for(std::chrono::seconds::zero()) == std::future_status::ready;
            }
            catch (const std::future_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        [[nodiscard]] TResult<void> Wait() const
        {
            if (!IsValid())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            try
            {
                Future_.wait();
                return {};
            }
            catch (const std::future_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        // Observes readiness, without consuming the state. Expiration is
        // neither cancellation nor proof of actual execution termination.
        template <std::same_as<Deadline> TInstant>
        [[nodiscard]] TResult<void> WaitUntil(TInstant deadline) const
        {
            const auto ready = IsReady();
            if (!ready)
            {
                return std::unexpected(ready.error());
            }
            if (*ready)
            {
                return {};
            }
            if (IsExpired(deadline, MonotonicClock::now()))
            {
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            }
            try
            {
                const auto status = Future_.wait_until(deadline);
                if (status == std::future_status::ready)
                {
                    return {};
                }
                if (status == std::future_status::timeout)
                {
                    return std::unexpected(std::make_error_code(std::errc::timed_out));
                }
                // A promise-backed channel cannot contain deferred work.
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            catch (const std::future_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        template <std::same_as<MonotonicDuration> TDuration>
        [[nodiscard]] TResult<void> WaitFor(TDuration duration) const
        {
            if (!IsValid())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            const auto deadline = MakeDeadline(MonotonicClock::now(), duration);
            if (!deadline)
            {
                return std::unexpected(deadline.error());
            }
            return WaitUntil(*deadline);
        }

        [[nodiscard]] TResult<T> Consume()
        {
            if (!IsValid())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            try
            {
                if constexpr (std::same_as<T, void>)
                {
                    Future_.get();
                    return {};
                }
                else
                {
                    // In-place construction preserves nested business results.
                    return TResult<T>{std::in_place, Future_.get()};
                }
            }
            catch (const std::future_error& error)
            {
                return std::unexpected(error.code());
            }
        }

    private:
        friend struct TCompletionChannel<T>;

        explicit TCompletionObserver(std::future<T>&& future) noexcept : Future_(std::move(future))
        {
        }

        std::future<T> Future_;
    };

    template <CCompletionPayload T> struct TCompletionChannel final
    {
        TCompletionProducer<T> Producer;
        TCompletionObserver<T> Observer;

        // Creation may allocate. No scheduler or worker is created.
        [[nodiscard]] static TResult<TCompletionChannel> Create()
        {
            try
            {
                std::promise<T> promise;
                auto future = promise.get_future();
                return TCompletionChannel{TCompletionProducer<T>{std::move(promise)},
                                          TCompletionObserver<T>{std::move(future)}};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (const std::future_error& error)
            {
                return std::unexpected(error.code());
            }
        }
    };
} // namespace ue::execution
