#pragma once

#include <ue/foundation/Error.hpp>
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
    concept CEventPayload = std::is_object_v<T> && !std::is_array_v<T> && requires { sizeof(T); } &&
                            std::is_nothrow_destructible_v<T>;

    template <CEventPayload T> class TWaitingEventSource;

    // Optional bounded local fan-out. The owner ends all concurrent use before
    // destruction. Published objects and borrowed state must remain stable.
    template <CEventPayload T> class TEventSource final
    {
        struct SIdentity final
        {
        };

    public:
        using Event = std::shared_ptr<const T>;

        // Copyable opaque identity. It owns neither source nor pending events.
        // Destroying a handle does not unsubscribe.
        class Subscription final
        {
        public:
            Subscription() noexcept = default;

        private:
            friend TEventSource;
            Subscription(std::size_t index, std::shared_ptr<const SIdentity> identity) noexcept
                : Index_(index), Identity_(std::move(identity))
            {
            }
            std::size_t Index_ = 0;
            std::shared_ptr<const SIdentity> Identity_;
        };

        TEventSource(const TEventSource&) = delete;
        TEventSource& operator=(const TEventSource&) = delete;
        TEventSource(TEventSource&&) = delete;
        TEventSource& operator=(TEventSource&&) = delete;
        ~TEventSource() = default;

        [[nodiscard]] static TResult<std::unique_ptr<TEventSource>>
        Create(std::size_t maxSubscriptions, std::size_t capacity) noexcept
        {
            if (maxSubscriptions == 0 || capacity == 0)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            constexpr auto limit = std::numeric_limits<std::size_t>::max();
            if (maxSubscriptions > limit / sizeof(std::unique_ptr<SQueue>) ||
                capacity > limit / sizeof(Event) / maxSubscriptions)
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            try
            {
                return std::unique_ptr<TEventSource>{new TEventSource(maxSubscriptions, capacity)};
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

        [[nodiscard]] TResult<Subscription> Subscribe() noexcept
        {
            try
            {
                // Check before allocating, then recheck after allocation because
                // another publisher, subscriber or closer may have progressed.
                {
                    const std::lock_guard lock{Mutex_};
                    if (Closed_)
                    {
                        return std::unexpected(std::make_error_code(std::errc::broken_pipe));
                    }
                    if (FindFree() == Slots_.size())
                    {
                        return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
                    }
                }
                auto queue = std::make_unique<SQueue>(Capacity_);
                const std::lock_guard lock{Mutex_};
                if (Closed_)
                {
                    return std::unexpected(std::make_error_code(std::errc::broken_pipe));
                }
                const auto index = FindFree();
                if (index == Slots_.size())
                {
                    return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
                }
                Subscription result{index, queue->Identity};
                Slots_[index].swap(queue);
                return result;
            }
            catch (const std::length_error&)
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        [[nodiscard]] TResult<std::size_t> Unsubscribe(const Subscription& subscription) noexcept
        {
            std::unique_ptr<SQueue> retired;
            try
            {
                const std::lock_guard lock{Mutex_};
                if (!DetachLocked(subscription, retired))
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
            // Retire outside the mutex, including arbitrary payload deleters.
            return retired->Count;
        }

        [[nodiscard]] TResult<std::size_t> TryPublish(const Event& event) noexcept
        {
            // Reject non-owning aliasing pointers as well as null pointers.
            // An owning alias must still guarantee the pointed-to lifetime.
            if (!event || event.use_count() == 0)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            try
            {
                const std::lock_guard lock{Mutex_};
                return PublishLocked(event);
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        [[nodiscard]] TResult<Event> TryReceive(const Subscription& subscription) noexcept
        {
            try
            {
                const std::lock_guard lock{Mutex_};
                return ReceiveLocked(subscription);
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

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
        friend class TWaitingEventSource<T>;

        [[nodiscard]] TResult<std::size_t> PublishLocked(const Event& event) noexcept
        {
            if (Closed_)
            {
                return std::unexpected(std::make_error_code(std::errc::broken_pipe));
            }
            for (const auto& queue : Slots_)
            {
                if (queue && queue->Count == Capacity_)
                {
                    return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
                }
            }
            std::size_t admitted = 0;
            for (const auto& queue : Slots_)
            {
                if (queue)
                {
                    // This slot is empty. Copying shared ownership cannot
                    // invoke a payload deleter or allocate a control block.
                    queue->Events[queue->Tail] = event;
                    Advance(queue->Tail);
                    ++queue->Count;
                    ++admitted;
                }
            }
            return admitted;
        }

        [[nodiscard]] TResult<Event> ReceiveLocked(const Subscription& subscription) noexcept
        {
            Event received;
            auto* queue = Find(subscription);
            if (queue == nullptr)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            if (queue->Count == 0)
            {
                return std::unexpected(
                    std::make_error_code(Closed_ ? std::errc::broken_pipe
                                                 : std::errc::resource_unavailable_try_again));
            }
            received.swap(queue->Events[queue->Head]);
            Advance(queue->Head);
            --queue->Count;
            return received;
        }

        struct SQueue final
        {
            explicit SQueue(std::size_t capacity)
                : Events(capacity), Identity(std::make_shared<const SIdentity>())
            {
            }
            std::vector<Event> Events;
            std::shared_ptr<const SIdentity> Identity;
            std::size_t Head = 0;
            std::size_t Tail = 0;
            std::size_t Count = 0;
        };

        bool DetachLocked(const Subscription& subscription, std::unique_ptr<SQueue>& retired) noexcept
        {
            if (Find(subscription) == nullptr)
            {
                return false;
            }
            retired.swap(Slots_[subscription.Index_]);
            return true;
        }

        explicit TEventSource(std::size_t maxSubscriptions, std::size_t capacity)
            : Slots_(maxSubscriptions), Capacity_(capacity)
        {
        }

        [[nodiscard]] std::size_t FindFree() const noexcept
        {
            for (std::size_t i = 0; i < Slots_.size(); ++i)
            {
                if (!Slots_[i])
                {
                    return i;
                }
            }
            return Slots_.size();
        }

        [[nodiscard]] SQueue* Find(const Subscription& subscription) noexcept
        {
            if (!subscription.Identity_ || subscription.Index_ >= Slots_.size())
            {
                return nullptr;
            }
            auto* queue = Slots_[subscription.Index_].get();
            return queue != nullptr && queue->Identity == subscription.Identity_ ? queue : nullptr;
        }

        void Advance(std::size_t& index) const noexcept
        {
            if (++index == Capacity_)
            {
                index = 0;
            }
        }

        std::vector<std::unique_ptr<SQueue>> Slots_;
        const std::size_t Capacity_;
        std::mutex Mutex_;
        bool Closed_ = false;
    };
} // namespace ue::execution
