#include <ue/execution/ExecutionWorker.hpp>
#include <ue/execution/FlowControl.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <latch>
#include <memory>
#include <span>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace
{
    using namespace ue::execution;
    using Message = TWaitingMessageChannel<int>;
    using Events = TWaitingEventSource<int>;
    using Byte = std::byte;

    static_assert(!std::is_copy_constructible_v<Message>);
    static_assert(!std::is_move_constructible_v<Events>);
    static_assert(!std::is_move_constructible_v<WaitingByteStream>);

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

    bool TestMessage()
    {
        auto channel = Message::Create(1);
        if (!channel || !IsError(Message::Create(0), std::errc::invalid_argument))
        {
            return false;
        }
        std::stop_source stop;
        static_cast<void>(stop.request_stop());
        const auto token = stop.get_token();
        const OptionalDeadline expired{Deadline::min()};
        auto first = std::make_unique<int>(1);
        auto second = std::make_unique<int>(2);
        const auto* identity = second.get();
        Message::Pointer empty;
        if (!IsError((*channel)->Send(empty, token, expired), std::errc::invalid_argument) ||
            !(*channel)->Send(first, token, expired) || first ||
            !IsError((*channel)->TrySend(second), std::errc::no_buffer_space) ||
            !IsError((*channel)->Send(second, token, expired), std::errc::operation_canceled) ||
            !IsError((*channel)->Send(second, {}, expired), std::errc::timed_out) ||
            second.get() != identity)
        {
            return false;
        }
        std::latch entered{1};
        ue::TResult<void> sent;
        auto worker = ExecutionWorker::Start(
            [&](std::stop_token workerToken) noexcept
            {
                entered.count_down();
                sent = (*channel)->Send(second, workerToken, {});
            });
        if (!worker)
        {
            return false;
        }
        entered.wait();
        const auto received = (*channel)->TryReceive();
        if (!received)
        {
            static_cast<void>((*channel)->Close());
            return false;
        }
        const auto joined = worker->Join();
        const auto closed = (*channel)->Close();
        const auto drained = (*channel)->Receive(token, expired);
        return joined && sent && !second && **received == 1 && closed && *closed && drained &&
               drained->get() == identity &&
               IsError((*channel)->Receive(token, expired), std::errc::broken_pipe);
    }

    bool TestCancellationAndClose()
    {
        auto channel = Message::Create(1);
        if (!channel)
        {
            return false;
        }
        std::latch entered{1};
        ue::TResult<Message::Pointer> result;
        auto worker = ExecutionWorker::Start(
            [&](std::stop_token token) noexcept
            {
                entered.count_down();
                result = (*channel)->Receive(token, {});
            });
        if (!worker)
        {
            return false;
        }
        entered.wait();
        const auto requested = worker->RequestStop();
        const auto joined = worker->Join();
        if (!requested || !joined || !IsError(result, std::errc::operation_canceled))
        {
            return false;
        }
        std::latch next{1};
        auto closer = ExecutionWorker::Start(
            [&](std::stop_token token) noexcept
            {
                next.count_down();
                result = (*channel)->Receive(token, {});
            });
        if (!closer)
        {
            return false;
        }
        next.wait();
        const auto closed = (*channel)->Close();
        const auto closedJoin = closer->Join();
        return closed && *closed && closedJoin && IsError(result, std::errc::broken_pipe);
    }

    bool TestEvents()
    {
        auto source = Events::Create(2, 1);
        if (!source || !IsError(Events::Create(0, 1), std::errc::invalid_argument))
        {
            return false;
        }
        const auto first = (*source)->Subscribe();
        const auto second = (*source)->Subscribe();
        const auto event = std::make_shared<const int>(7);
        const OptionalDeadline expired{Deadline::min()};
        std::stop_source stop;
        static_cast<void>(stop.request_stop());
        if (!first || !second)
        {
            return false;
        }
        const auto published = (*source)->Publish(event, {}, expired);
        const auto full = (*source)->Publish(event, {}, expired);
        const auto cancelled = (*source)->Publish(event, stop.get_token(), expired);
        const auto received = (*source)->Receive(*first, {}, expired);
        if (!published || *published != 2 || !IsError(full, std::errc::timed_out) ||
            !IsError(cancelled, std::errc::operation_canceled) || !received ||
            received->get() != event.get() ||
            !IsError((*source)->Receive(*first, {}, expired), std::errc::timed_out))
        {
            return false;
        }
        std::latch entered{1};
        ue::TResult<std::size_t> resumed{0U};
        auto worker = ExecutionWorker::Start(
            [&](std::stop_token token) noexcept
            {
                entered.count_down();
                resumed = (*source)->Publish(event, token, {});
            });
        if (!worker)
        {
            return false;
        }
        entered.wait();
        const auto retired = (*source)->Unsubscribe(*second);
        const auto joined = worker->Join();
        const auto again = (*source)->TryReceive(*first);
        const auto stale = (*source)->Receive(*second, {}, expired);
        if (!retired || *retired != 1 || !joined || !resumed || *resumed != 1 || !again ||
            again->get() != event.get() || stale || stale.error() != ue::EErrorCode::InvalidState)
        {
            return false;
        }
        std::latch receiving{1};
        ue::TResult<Events::Event> invalid;
        auto receiver = ExecutionWorker::Start(
            [&](std::stop_token token) noexcept
            {
                receiving.count_down();
                invalid = (*source)->Receive(*first, token, {});
            });
        if (!receiver)
        {
            return false;
        }
        receiving.wait();
        const auto last = (*source)->Unsubscribe(*first);
        const auto receiverJoin = receiver->Join();
        const auto zero = (*source)->Publish(event, stop.get_token(), expired);
        const auto closed = (*source)->Close();
        return last && *last == 0 && receiverJoin && !invalid &&
               invalid.error() == ue::EErrorCode::InvalidState && zero && *zero == 0 && closed &&
               *closed && IsError((*source)->Publish(event, {}, expired), std::errc::broken_pipe);
    }

    bool TestReentrantRetirement()
    {
        bool armed = false;
        bool called = false;
        auto source = Events::Create(1, 1);
        if (!source)
        {
            return false;
        }
        const auto sub = (*source)->Subscribe();
        if (!sub)
        {
            return false;
        }
        Events::Event event{new int{1},
                            [&](const int* payload) noexcept
                            {
                                if (armed)
                                {
                                    const auto closed = (*source)->Close();
                                    called = closed && *closed;
                                }
                                delete payload;
                            }};
        const auto published = (*source)->TryPublish(event);
        if (!published || *published != 1)
        {
            return false;
        }
        armed = true;
        event.reset();
        const auto retired = (*source)->Unsubscribe(*sub);
        armed = false;
        return retired && *retired == 1 && called;
    }

    bool TestStreamProgress()
    {
        auto stream = WaitingByteStream::Create(2);
        if (!stream || !IsError(WaitingByteStream::Create(0), std::errc::invalid_argument))
        {
            return false;
        }
        const std::array input{Byte{1}, Byte{2}, Byte{3}};
        std::array output{Byte{99}, Byte{99}, Byte{99}};
        const OptionalDeadline expired{Deadline::min()};
        if (!IsError((*stream)->Read({}, {}, expired), std::errc::invalid_argument) ||
            !IsError((*stream)->Write({}, {}, expired), std::errc::invalid_argument))
        {
            return false;
        }
        auto progress = (*stream)->WriteAll(input, {}, expired);
        if (progress.Transferred != 2 || progress.Stop != ETransferStop::Expired ||
            progress.Error != std::errc::timed_out)
        {
            return false;
        }
        std::stop_source stop;
        static_cast<void>(stop.request_stop());
        progress = (*stream)->ReadAll(output, stop.get_token(), expired);
        if (progress.Transferred != 2 || progress.Stop != ETransferStop::Cancelled ||
            progress.Error != std::errc::operation_canceled ||
            output != std::array{Byte{1}, Byte{2}, Byte{99}})
        {
            return false;
        }
        progress = (*stream)->WriteAll(std::span{input}.last(1), {}, expired);
        const auto closed = (*stream)->Close();
        if (progress.Transferred != 1 || progress.Stop != ETransferStop::Completed ||
            progress.Error || !closed || !*closed)
        {
            return false;
        }
        output.fill(Byte{99});
        progress = (*stream)->ReadAll(output, {}, expired);
        if (progress.Transferred != 1 || progress.Stop != ETransferStop::EndOfStream ||
            progress.Error || output != std::array{Byte{3}, Byte{99}, Byte{99}})
        {
            return false;
        }
        progress = (*stream)->WriteAll(input, {}, expired);
        const auto empty = (*stream)->ReadAll({}, stop.get_token(), expired);
        return progress.Transferred == 0 && progress.Stop == ETransferStop::Failed &&
               progress.Error == std::errc::broken_pipe && empty.Transferred == 0 &&
               empty.Stop == ETransferStop::Completed;
    }

    bool TestStreamConcurrent()
    {
        auto stream = WaitingByteStream::Create(2);
        if (!stream)
        {
            return false;
        }
        const std::array input{Byte{1}, Byte{2}, Byte{3}, Byte{4}, Byte{5}};
        std::array<Byte, 5> output{};
        STransferProgress written{};
        auto worker = ExecutionWorker::Start(
            [&](std::stop_token token) noexcept
            {
                written = (*stream)->WriteAll(input, token, {});
                static_cast<void>((*stream)->Close());
            });
        if (!worker)
        {
            return false;
        }
        const auto read = (*stream)->ReadAll(output, {}, {});
        const auto joined = worker->Join();
        return joined && written.Stop == ETransferStop::Completed &&
               written.Transferred == input.size() && read.Stop == ETransferStop::Completed &&
               read.Transferred == output.size() && input == output;
    }

    bool TestObservation()
    {
        const SInteractionObservation unknown{};
        const SInteractionObservation expired{EObservedOutcome::Expired, EObservedEffects::Partial,
                                              std::make_error_code(std::errc::timed_out)};
        return unknown.Outcome == EObservedOutcome::Indeterminate &&
               unknown.Effects == EObservedEffects::Indeterminate &&
               expired.Outcome == EObservedOutcome::Expired &&
               expired.Effects == EObservedEffects::Partial;
    }
} // namespace

int main()
{
    if (!Check(TestMessage(), "Message backpressure and ownership") ||
        !Check(TestCancellationAndClose(), "Cancellation and closure wakeup") ||
        !Check(TestEvents(), "Event collective admission and retirement") ||
        !Check(TestReentrantRetirement(), "Reentrant retirement") ||
        !Check(TestStreamProgress(), "Partial stream results") ||
        !Check(TestStreamConcurrent(), "Concurrent progressive transfer") ||
        !Check(TestObservation(), "Independent outcome and effects"))
    {
        return EXIT_FAILURE;
    }
    std::cout << "Flow control: OK\n";
    return EXIT_SUCCESS;
}
