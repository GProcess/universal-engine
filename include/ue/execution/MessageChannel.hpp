#pragma once

#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <expected>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace ue::execution
{
    template <typename T>
    concept CMessagePayload = std::is_object_v<T> && !std::is_array_v<T> &&
                              requires { sizeof(T); } && std::is_nothrow_destructible_v<T>;

    template <CMessagePayload T> class TWaitingMessageChannel;

    // Optional native local MPMC channel. The owner must end all concurrent
    // uses before destruction. Only pointer ownership moves under the mutex.
    template <CMessagePayload T> class TMessageChannel final
    {
    public:
        using Pointer = std::unique_ptr<T>;

        TMessageChannel(const TMessageChannel&) = delete;
        TMessageChannel& operator=(const TMessageChannel&) = delete;
        TMessageChannel(TMessageChannel&&) = delete;
        TMessageChannel& operator=(TMessageChannel&&) = delete;
        ~TMessageChannel() = default;

        [[nodiscard]] static TResult<std::unique_ptr<TMessageChannel>>
        Create(std::size_t capacity) noexcept
        {
            if (capacity == 0)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            if (capacity > std::numeric_limits<std::size_t>::max() / sizeof(Pointer))
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            try
            {
                return std::unique_ptr<TMessageChannel>{new TMessageChannel(capacity)};
            }
            catch (const std::length_error&)
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        [[nodiscard]] std::size_t Capacity() const noexcept
        {
            return Slots_.size();
        }

        // Success empties message. Failure leaves it unchanged. The caller
        // must not concurrently access or mutate the supplied owner.
        [[nodiscard]] TResult<void> TrySend(Pointer& message) noexcept
        {
            if (!message)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            try
            {
                const std::lock_guard lock{Mutex_};
                return SendLocked(message);
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        [[nodiscard]] TResult<Pointer> TryReceive() noexcept
        {
            try
            {
                const std::lock_guard lock{Mutex_};
                return ReceiveLocked();
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        // First close returns true, subsequent closes false. Queued
        // messages remain available; no future send is admitted.
        [[nodiscard]] TResult<bool> Close() noexcept
        {
            try
            {
                const std::lock_guard lock{Mutex_};
                return !std::exchange(Closed_, true);
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

    private:
        friend class TWaitingMessageChannel<T>;

        [[nodiscard]] TResult<void> SendLocked(Pointer& message) noexcept
        {
            if (Closed_)
            {
                return std::unexpected(std::make_error_code(std::errc::broken_pipe));
            }
            if (Count_ == Capacity())
            {
                return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
            }
            Slots_[Tail_].swap(message);
            Advance(Tail_);
            ++Count_;
            return {};
        }

        [[nodiscard]] TResult<Pointer> ReceiveLocked() noexcept
        {
            Pointer received;
            if (Count_ == 0)
            {
                return std::unexpected(
                    std::make_error_code(Closed_ ? std::errc::broken_pipe
                                                 : std::errc::resource_unavailable_try_again));
            }
            received.swap(Slots_[Head_]);
            Advance(Head_);
            --Count_;
            return received;
        }

        explicit TMessageChannel(std::size_t capacity) : Slots_(capacity)
        {
        }

        void Advance(std::size_t& index) const noexcept
        {
            if (++index == Capacity())
            {
                index = 0;
            }
        }

        std::vector<Pointer> Slots_;
        std::mutex Mutex_;
        std::size_t Head_ = 0;
        std::size_t Tail_ = 0;
        std::size_t Count_ = 0;
        bool Closed_ = false;
    };
} // namespace ue::execution
