#include <ue/execution/ExecutionWorker.hpp>
#include <ue/execution/MessageChannel.hpp>
#include <ue/information/Value.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <latch>
#include <limits>
#include <memory>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace
{
    using ue::execution::CMessagePayload;
    using ue::execution::ExecutionWorker;
    using ue::execution::TMessageChannel;

    struct SImmovable
    {
        explicit SImmovable(int& destroyed) noexcept : Destroyed(destroyed)
        {
        }
        SImmovable(const SImmovable&) = delete;
        SImmovable(SImmovable&&) = delete;
        ~SImmovable() noexcept
        {
            ++Destroyed;
        }
        int& Destroyed;
    };

    struct SThrowingDestructor
    {
        ~SThrowingDestructor() noexcept(false);
    };

    struct SIncomplete;
    static_assert(CMessagePayload<int>);
    static_assert(CMessagePayload<SImmovable>);
    static_assert(CMessagePayload<ue::information::Value>);
    static_assert(!CMessagePayload<void>);
    static_assert(!CMessagePayload<int&>);
    static_assert(!CMessagePayload<int[]>);
    static_assert(!CMessagePayload<SIncomplete>);
    static_assert(!CMessagePayload<SThrowingDestructor>);
    using Channel = TMessageChannel<int>;
    static_assert(!std::is_default_constructible_v<Channel>);
    static_assert(!std::is_copy_constructible_v<Channel>);
    static_assert(!std::is_copy_assignable_v<Channel>);
    static_assert(!std::is_move_constructible_v<Channel>);
    static_assert(!std::is_move_assignable_v<Channel>);

    template <typename T> concept CAcceptsTemporary = requires(T& channel) {
        channel.TrySend(std::make_unique<int>(1));
    };
    static_assert(!CAcceptsTemporary<Channel>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }
        return condition;
    }

    template <typename T> bool IsError(const ue::TResult<T>& result, std::errc error)
    {
        return !result && result.error() == error;
    }

    bool TestBoundaries()
    {
        if (!Check(IsError(Channel::Create(0), std::errc::invalid_argument) &&
                       IsError(Channel::Create(std::numeric_limits<std::size_t>::max()),
                               std::errc::value_too_large),
                   "Reject zero and unrepresentable capacity"))
        {
            return false;
        }
        auto created = Channel::Create(1);
        if (!Check(created.has_value(), "Create capacity-one channel"))
        {
            return false;
        }
        auto channel = std::move(*created);
        std::unique_ptr<int> empty;
        auto first = std::make_unique<int>(11);
        auto second = std::make_unique<int>(22);
        const auto* firstAddress = first.get();
        const auto* secondAddress = second.get();
        if (!Check(channel->Capacity() == 1 &&
                       IsError(channel->TrySend(empty), std::errc::invalid_argument) &&
                       IsError(channel->TryReceive(), std::errc::resource_unavailable_try_again) &&
                       channel->TrySend(first) && !first &&
                       IsError(channel->TrySend(second), std::errc::no_buffer_space) &&
                       second.get() == secondAddress,
                   "Capacity, empty, null, transfer and retained rejection"))
        {
            return false;
        }
        auto received = channel->TryReceive();
        if (!Check(received && received->get() == firstAddress && **received == 11 &&
                       channel->TrySend(second) && !second,
                   "Receive exact object and reuse capacity"))
        {
            return false;
        }
        auto retained = std::make_unique<int>(33);
        const auto* retainedAddress = retained.get();
        const auto closed = channel->Close();
        const auto repeated = channel->Close();
        auto drained = channel->TryReceive();
        return Check(closed && *closed && repeated && !*repeated && drained &&
                         drained->get() == secondAddress && **drained == 22 &&
                         IsError(channel->TrySend(retained), std::errc::broken_pipe) &&
                         retained.get() == retainedAddress &&
                         IsError(channel->TrySend(empty), std::errc::invalid_argument) &&
                         IsError(channel->TryReceive(), std::errc::broken_pipe),
                     "Permanent close drains accepted messages and retains rejected payload");
    }

    bool TestFifo()
    {
        auto channel = Channel::Create(3);
        if (!Check(channel.has_value(), "Create wraparound channel"))
        {
            return false;
        }
        auto send = [&](int value)
        {
            auto message = std::make_unique<int>(value);
            return (*channel)->TrySend(message).has_value() && !message;
        };
        auto receive = [&](int value)
        {
            auto message = (*channel)->TryReceive();
            return message && **message == value;
        };
        return Check(send(1) && send(2) && send(3) && receive(1) && send(4) && receive(2) &&
                         send(5) && receive(3) && receive(4) && receive(5) &&
                         IsError((*channel)->TryReceive(), std::errc::resource_unavailable_try_again),
                     "FIFO and circular wraparound");
    }

    bool TestPayloadLifetime()
    {
        int destroyed = 0;
        using ImmovableChannel = TMessageChannel<SImmovable>;
        {
            auto channel = ImmovableChannel::Create(1);
            if (!Check(channel.has_value(), "Create immovable channel"))
            {
                return false;
            }
            auto first = std::make_unique<SImmovable>(destroyed);
            auto second = std::make_unique<SImmovable>(destroyed);
            const auto* address = first.get();
            if (!Check((*channel)->TrySend(first) && !first && destroyed == 0 &&
                           IsError((*channel)->TrySend(second), std::errc::no_buffer_space) &&
                           second && destroyed == 0,
                       "No payload destruction on admission or rejection"))
            {
                return false;
            }
            auto received = (*channel)->TryReceive();
            if (!Check(received && received->get() == address && destroyed == 0,
                       "Receive immovable object without copying or moving it"))
            {
                return false;
            }
            received->reset();
            if (!Check(destroyed == 1 && (*channel)->TrySend(second) && !second &&
                           (*channel)->Close() && destroyed == 1,
                       "Close preserves remaining payload"))
            {
                return false;
            }
        }
        return Check(destroyed == 2, "Unreceived payload is destroyed once at owner destruction");
    }

    bool TestDynamicMessage()
    {
        auto channel = TMessageChannel<ue::information::Value>::Create(1);
        if (!Check(channel.has_value(), "Create dynamic message channel"))
        {
            return false;
        }
        auto message =
            std::make_unique<ue::information::Value>(ue::information::Value::Make<int>(73));
        const auto* address = message.get();
        if (!Check((*channel)->TrySend(message) && !message, "Transfer dynamic representation"))
        {
            return false;
        }
        const auto received = (*channel)->TryReceive();
        return Check(received && received->get() == address && (*received)->HasValue() &&
                         (*received)->NativeType() == &typeid(int),
                     "Native dynamic representation is not converted or copied");
    }

    bool TestConcurrentTransfer()
    {
        constexpr std::size_t Count = 64;
        constexpr std::size_t Total = Count * 4;
        auto channel = Channel::Create(Total);
        if (!Check(channel.has_value(), "Create MPMC channel"))
        {
            return false;
        }
        // Enough initial messages for both consumers, and enough capacity
        // for every producer, regardless of thread scheduling.
        for (std::size_t i = 0; i < Count * 2; ++i)
        {
            auto message = std::make_unique<int>(static_cast<int>(i));
            if (!(*channel)->TrySend(message))
            {
                return false;
            }
        }
        using Messages = std::array<std::unique_ptr<int>, Count>;
        Messages first{};
        Messages second{};
        for (std::size_t i = 0; i < Count; ++i)
        {
            first[i] = std::make_unique<int>(static_cast<int>(Count * 2 + i));
            second[i] = std::make_unique<int>(static_cast<int>(Count * 3 + i));
        }
        std::array<int, Count> left{};
        std::array<int, Count> right{};
        bool sentFirst = false;
        bool sentSecond = false;
        bool receivedLeft = false;
        bool receivedRight = false;
        std::latch start{1};
        auto produce = [&](Messages& messages, bool& success) noexcept
        {
            start.wait();
            success = true;
            for (auto& message : messages)
            {
                if (!(*channel)->TrySend(message) || message)
                {
                    success = false;
                    return;
                }
            }
        };
        auto consume = [&](std::array<int, Count>& values, bool& success) noexcept
        {
            start.wait();
            success = true;
            for (auto& value : values)
            {
                auto received = (*channel)->TryReceive();
                if (!received)
                {
                    success = false;
                    return;
                }
                value = **received;
            }
        };
        auto p1 = ExecutionWorker::Start([&](std::stop_token) noexcept
                                        { produce(first, sentFirst); });
        auto p2 = ExecutionWorker::Start([&](std::stop_token) noexcept
                                        { produce(second, sentSecond); });
        auto c1 = ExecutionWorker::Start([&](std::stop_token) noexcept
                                        { consume(left, receivedLeft); });
        auto c2 = ExecutionWorker::Start([&](std::stop_token) noexcept
                                        { consume(right, receivedRight); });
        // Always release the gate, including any launch failure, before
        // returning or destroying a successfully started worker.
        start.count_down();
        if (!Check(p1 && p2 && c1 && c2, "Start four independent workers"))
        {
            return false;
        }
        const auto j1 = p1->Join();
        const auto j2 = p2->Join();
        const auto j3 = c1->Join();
        const auto j4 = c2->Join();
        if (!Check(j1 && j2 && j3 && j4 && sentFirst && sentSecond && receivedLeft &&
                       receivedRight,
                   "All producer and consumer operations complete"))
        {
            return false;
        }
        std::array<unsigned int, Total> seen{};
        auto record = [&](int value)
        {
            return value >= 0 && static_cast<std::size_t>(value) < seen.size() &&
                   ++seen[static_cast<std::size_t>(value)] == 1;
        };
        for (const auto value : left)
        {
            if (!record(value))
            {
                return false;
            }
        }
        for (const auto value : right)
        {
            if (!record(value))
            {
                return false;
            }
        }
        const auto closed = (*channel)->Close();
        if (!Check(closed && *closed, "Close after concurrent operations"))
        {
            return false;
        }
        for (std::size_t i = 0; i < Count * 2; ++i)
        {
            const auto message = (*channel)->TryReceive();
            if (!message || !record(**message))
            {
                return false;
            }
        }
        for (const auto count : seen)
        {
            if (count != 1)
            {
                return false;
            }
        }
        return Check(IsError((*channel)->TryReceive(), std::errc::broken_pipe),
                     "Every admitted identity received exactly once in local test");
    }

    bool TestConcurrentClose()
    {
        auto channel = Channel::Create(1);
        auto message = std::make_unique<int>(47);
        if (!Check(channel.has_value(), "Create close-race channel"))
        {
            return false;
        }
        std::latch start{1};
        bool admitted = false;
        bool refused = false;
        bool closed = false;
        auto sender = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                const auto sent = (*channel)->TrySend(message);
                admitted = sent.has_value();
                refused = IsError(sent, std::errc::broken_pipe);
            });
        auto closer = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                const auto result = (*channel)->Close();
                closed = result && *result;
            });
        start.count_down();
        if (!Check(sender && closer, "Start close-race workers"))
        {
            return false;
        }
        const auto sentJoin = sender->Join();
        const auto closedJoin = closer->Join();
        if (!Check(sentJoin && closedJoin && closed && admitted != refused,
                   "Close race has one valid admission outcome"))
        {
            return false;
        }
        if (admitted)
        {
            const auto received = (*channel)->TryReceive();
            if (!Check(!message && received && **received == 47,
                       "Admitted message remains drainable"))
            {
                return false;
            }
        }
        else if (!Check(message && *message == 47, "Rejected message stays with sender"))
        {
            return false;
        }
        return Check(IsError((*channel)->TryReceive(), std::errc::broken_pipe),
                     "No further message after closure and drain");
    }
} // namespace

int main()
{
    if (!TestBoundaries() || !TestFifo() || !TestPayloadLifetime() || !TestDynamicMessage() ||
        !TestConcurrentTransfer() || !TestConcurrentClose())
    {
        return EXIT_FAILURE;
    }
    std::cout << "Message channel: OK\n";
    return EXIT_SUCCESS;
}
