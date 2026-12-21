#pragma once

#include <ue/execution/EventSource.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace ue::benchmarks
{
    enum class EEventPhase
    {
        Create,
        Subscribe,
        Unsubscribe,
        Zero,
        One,
        Four,
        Receive,
        Saturated,
        Reuse,
        Close
    };

    // Independent bounded vector/mutex reference. Identity lookup scans
    // active slots; circular indexing uses modulo rather than a tail index.
    class ReferenceEventSource final
    {
        struct SIdentity final
        {
        };

    public:
        using Event = std::shared_ptr<const int>;
        using Subscription = std::shared_ptr<const SIdentity>;
        explicit ReferenceEventSource(std::size_t maximum, std::size_t capacity);
        [[nodiscard]] TResult<Subscription> Subscribe();
        [[nodiscard]] TResult<std::size_t> Unsubscribe(const Subscription& subscription);
        [[nodiscard]] TResult<std::size_t> TryPublish(const Event& event);
        [[nodiscard]] TResult<Event> TryReceive(const Subscription& subscription);
        [[nodiscard]] TResult<bool> Close();

    private:
        struct SQueue
        {
            explicit SQueue(std::size_t capacity);
            std::vector<Event> Events;
            Subscription Identity;
            std::size_t Head = 0;
            std::size_t Count = 0;
        };
        std::vector<std::unique_ptr<SQueue>> Slots_;
        std::size_t Capacity_;
        std::mutex Mutex_;
        bool Closed_ = false;
    };

    using NativeEventSource = execution::TEventSource<int>;

    [[nodiscard]] TResult<std::unique_ptr<NativeEventSource>>
    TryCreateNativeEvent(std::size_t maximum, std::size_t capacity) noexcept;
    [[nodiscard]] TResult<NativeEventSource::Subscription>
    TrySubscribeNativeEvent(NativeEventSource& source) noexcept;

    struct SEventState
    {
        std::unique_ptr<ReferenceEventSource> Standard;
        std::unique_ptr<NativeEventSource> Native;
        std::array<ReferenceEventSource::Subscription, 4> StandardSubscriptions;
        std::array<NativeEventSource::Subscription, 4> NativeSubscriptions;
        std::shared_ptr<const int> Event;
    };

    void PrepareStandardEvent(EEventPhase phase, SEventState& state);
    void PrepareNativeEvent(EEventPhase phase, SEventState& state);
    [[nodiscard]] std::uint64_t RunStandardEvent(EEventPhase phase, SEventState& state);
    [[nodiscard]] std::uint64_t RunNativeEvent(EEventPhase phase, SEventState& state);
} // namespace ue::benchmarks
