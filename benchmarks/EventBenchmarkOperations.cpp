#include "EventBenchmarkOperations.hpp"

#include <expected>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ue::benchmarks
{
    ReferenceEventSource::SQueue::SQueue(std::size_t capacity)
        : Events(capacity), Identity(std::make_shared<const SIdentity>())
    {
    }

    ReferenceEventSource::ReferenceEventSource(std::size_t maximum, std::size_t capacity)
        : Slots_(maximum), Capacity_(capacity)
    {
    }

    TResult<ReferenceEventSource::Subscription> ReferenceEventSource::Subscribe()
    {
        auto queue = std::make_unique<SQueue>(Capacity_);
        const std::lock_guard lock{Mutex_};
        if (Closed_)
        {
            return std::unexpected(std::make_error_code(std::errc::broken_pipe));
        }
        for (auto& slot : Slots_)
        {
            if (!slot)
            {
                auto identity = queue->Identity;
                slot.swap(queue);
                return identity;
            }
        }
        return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
    }

    TResult<std::size_t> ReferenceEventSource::Unsubscribe(const Subscription& subscription)
    {
        std::unique_ptr<SQueue> retired;
        {
            const std::lock_guard lock{Mutex_};
            for (auto& slot : Slots_)
            {
                if (slot && slot->Identity == subscription)
                {
                    retired.swap(slot);
                    break;
                }
            }
        }
        if (!retired)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }
        return retired->Count;
    }

    TResult<std::size_t> ReferenceEventSource::TryPublish(const Event& event)
    {
        if (!event || event.use_count() == 0)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }
        const std::lock_guard lock{Mutex_};
        if (Closed_)
        {
            return std::unexpected(std::make_error_code(std::errc::broken_pipe));
        }
        for (const auto& slot : Slots_)
        {
            if (slot && slot->Count == Capacity_)
            {
                return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
            }
        }
        std::size_t count = 0;
        for (const auto& slot : Slots_)
        {
            if (slot)
            {
                slot->Events[(slot->Head + slot->Count) % Capacity_] = event;
                ++slot->Count;
                ++count;
            }
        }
        return count;
    }

    TResult<ReferenceEventSource::Event>
    ReferenceEventSource::TryReceive(const Subscription& subscription)
    {
        const std::lock_guard lock{Mutex_};
        for (const auto& slot : Slots_)
        {
            if (slot && slot->Identity == subscription)
            {
                if (slot->Count == 0)
                {
                    return std::unexpected(
                        std::make_error_code(Closed_ ? std::errc::broken_pipe
                                                     : std::errc::resource_unavailable_try_again));
                }
                auto received = std::move(slot->Events[slot->Head]);
                slot->Head = (slot->Head + 1) % Capacity_;
                --slot->Count;
                return received;
            }
        }
        return std::unexpected(make_error_code(EErrorCode::InvalidState));
    }

    TResult<bool> ReferenceEventSource::Close()
    {
        const std::lock_guard lock{Mutex_};
        return !std::exchange(Closed_, true);
    }

    TResult<std::unique_ptr<NativeEventSource>> TryCreateNativeEvent(std::size_t maximum,
                                                                     std::size_t capacity) noexcept
    {
        return NativeEventSource::Create(maximum, capacity);
    }

    TResult<NativeEventSource::Subscription>
    TrySubscribeNativeEvent(NativeEventSource& source) noexcept
    {
        return source.Subscribe();
    }

    namespace
    {
        constexpr std::size_t Maximum = 4;
        constexpr std::size_t Capacity = 8;

        std::unique_ptr<NativeEventSource> CreateNative()
        {
            auto result = TryCreateNativeEvent(Maximum, Capacity);
            if (!result)
            {
                throw std::runtime_error("Event source creation failed");
            }
            return std::move(*result);
        }

        template <typename TSource, typename TSubscriptions>
        void Prepare(EEventPhase phase, TSource& source, TSubscriptions& subscriptions,
                     SEventState& state)
        {
            state.Event = std::make_shared<const int>(73);
            const auto count = phase == EEventPhase::Zero || phase == EEventPhase::Subscribe ||
                                       phase == EEventPhase::Close
                                   ? 0U
                               : phase == EEventPhase::Four || phase == EEventPhase::Reuse ||
                                       phase == EEventPhase::Saturated
                                   ? 4U
                                   : 1U;
            for (std::size_t i = 0; i < count; ++i)
            {
                auto subscription = source.Subscribe();
                if (!subscription)
                {
                    throw std::runtime_error("Subscription setup failed");
                }
                subscriptions[i] = std::move(*subscription);
            }
            const auto queued = phase == EEventPhase::Saturated ? Capacity
                                : phase == EEventPhase::Receive || phase == EEventPhase::Unsubscribe
                                    ? 1U
                                    : 0U;
            for (std::size_t i = 0; i < queued; ++i)
            {
                const auto result = source.TryPublish(state.Event);
                if (!result || *result != count)
                {
                    throw std::runtime_error("Publication setup failed");
                }
            }
        }

        template <typename TSource, typename TSubscriptions>
        std::uint64_t Run(EEventPhase phase, TSource& source, TSubscriptions& subscriptions,
                          SEventState& state)
        {
            switch (phase)
            {
            case EEventPhase::Subscribe:
            {
                auto result = source.Subscribe();
                if (!result)
                {
                    return 0;
                }
                subscriptions[0] = std::move(*result);
                return 1;
            }
            case EEventPhase::Unsubscribe:
            {
                const auto result = source.Unsubscribe(subscriptions[0]);
                return result && *result == 1 ? 1U : 0U;
            }
            case EEventPhase::Zero:
            case EEventPhase::One:
            case EEventPhase::Four:
            {
                const auto result = source.TryPublish(state.Event);
                const auto count = phase == EEventPhase::Zero  ? 0U
                                   : phase == EEventPhase::One ? 1U
                                                               : 4U;
                return result && *result == count ? 1U : 0U;
            }
            case EEventPhase::Receive:
            {
                const auto result = source.TryReceive(subscriptions[0]);
                return result && result->get() == state.Event.get() ? 1U : 0U;
            }
            case EEventPhase::Saturated:
            {
                const auto result = source.TryPublish(state.Event);
                return !result && result.error() == std::errc::no_buffer_space ? 1U : 0U;
            }
            case EEventPhase::Reuse:
            {
                const auto result = source.TryPublish(state.Event);
                if (!result || *result != 4)
                {
                    return 0;
                }
                for (const auto& subscription : subscriptions)
                {
                    const auto received = source.TryReceive(subscription);
                    if (!received || received->get() != state.Event.get())
                    {
                        return 0;
                    }
                }
                return 1;
            }
            case EEventPhase::Close:
            {
                const auto result = source.Close();
                return result && *result ? 1U : 0U;
            }
            case EEventPhase::Create:
                break;
            }
            return 0;
        }
    } // namespace

    void PrepareStandardEvent(EEventPhase phase, SEventState& state)
    {
        if (phase != EEventPhase::Create)
        {
            state.Standard = std::make_unique<ReferenceEventSource>(Maximum, Capacity);
            Prepare(phase, *state.Standard, state.StandardSubscriptions, state);
        }
    }

    void PrepareNativeEvent(EEventPhase phase, SEventState& state)
    {
        if (phase != EEventPhase::Create)
        {
            state.Native = CreateNative();
            Prepare(phase, *state.Native, state.NativeSubscriptions, state);
        }
    }

    std::uint64_t RunStandardEvent(EEventPhase phase, SEventState& state)
    {
        if (phase == EEventPhase::Create)
        {
            state.Standard = std::make_unique<ReferenceEventSource>(Maximum, Capacity);
            return state.Standard ? 1U : 0U;
        }
        return Run(phase, *state.Standard, state.StandardSubscriptions, state);
    }

    std::uint64_t RunNativeEvent(EEventPhase phase, SEventState& state)
    {
        if (phase == EEventPhase::Create)
        {
            state.Native = CreateNative();
            return state.Native ? 1U : 0U;
        }
        return Run(phase, *state.Native, state.NativeSubscriptions, state);
    }
} // namespace ue::benchmarks
