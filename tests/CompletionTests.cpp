#include "Check.hpp"

#include <ue/execution/Cancellation.hpp>
#include <ue/execution/Completion.hpp>
#include <ue/execution/ExecutionLifecycle.hpp>

#include <chrono>

#include <cstdlib>
#include <expected>
#include <future>
#include <iostream>
#include <latch>
#include <memory>
#include <string_view>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>

namespace
{
    using ue::execution::CCompletionPayload;
    using ue::execution::TCompletionChannel;
    using ue::execution::TCompletionObserver;
    using ue::execution::TCompletionProducer;

    struct SThrowingMove
    {
        SThrowingMove(SThrowingMove&&) noexcept(false);
    };

    static_assert(CCompletionPayload<int>);
    static_assert(CCompletionPayload<void>);
    static_assert(CCompletionPayload<std::unique_ptr<int>>);
    static_assert(CCompletionPayload<ue::TResult<int>>);
    static_assert(!CCompletionPayload<int&>);
    static_assert(!CCompletionPayload<const int>);
    static_assert(!CCompletionPayload<int[2]>);
    static_assert(!CCompletionPayload<SThrowingMove>);
    static_assert(!CCompletionPayload<std::unexpected<std::error_code>>);
    static_assert(!std::is_copy_constructible_v<TCompletionProducer<int>>);
    static_assert(!std::is_copy_assignable_v<TCompletionObserver<int>>);
    static_assert(std::is_nothrow_move_constructible_v<TCompletionProducer<int>>);
    static_assert(std::is_nothrow_move_assignable_v<TCompletionObserver<int>>);

    using ue::tests::Check;

    template <typename T> bool Invalid(const ue::TResult<T>& result)
    {
        return !result && result.error() == ue::make_error_code(ue::EErrorCode::InvalidState);
    }

    bool TestImmediate()
    {
        auto channel = TCompletionChannel<int>::Create();
        if (!Check(channel.has_value(), "Create channel"))
        {
            return false;
        }

        const auto initial = channel->Observer.IsReady();
        if (!Check(channel->Producer.IsValid() && channel->Observer.IsValid() && initial &&
                       !*initial,
                   "Initially pending") ||
            !Check(channel->Producer.Publish(42).has_value(), "Publish once"))
        {
            return false;
        }

        const auto ready = channel->Observer.IsReady();
        if (!Check(!channel->Producer.IsValid() && ready && *ready && channel->Observer.Wait(),
                   "Published value is ready without consumption") ||
            !Check(Invalid(channel->Producer.Publish(7)), "Repeated publication refused"))
        {
            return false;
        }

        const auto value = channel->Observer.Consume();
        return Check(value && *value == 42 && !channel->Observer.IsValid() &&
                         Invalid(channel->Observer.Consume()) &&
                         Invalid(channel->Observer.IsReady()) && Invalid(channel->Observer.Wait()),
                     "Consume once and invalidate observer");
    }

    bool TestMoveOnly()
    {
        auto channel = TCompletionChannel<std::unique_ptr<int>>::Create();
        if (!Check(channel.has_value(), "Create owning channel"))
        {
            return false;
        }

        auto producer = std::move(channel->Producer);
        auto observer = std::move(channel->Observer);
        auto payload = std::make_unique<int>(73);
        const auto* address = payload.get();
        if (!Check(Invalid(channel->Producer.Publish(std::move(payload))) &&
                       payload.get() == address && Invalid(channel->Observer.Consume()),
                   "Moved-from endpoints reject without moving the payload") ||
            !Check(producer.Publish(std::move(payload)).has_value() && !payload,
                   "Transfer owning payload") ||
            !Check(Invalid(producer.Publish(std::move(payload))), "Repeated publish refused"))
        {
            return false;
        }
        auto result = observer.Consume();
        return Check(result && result->get() == address && **result == 73,
                     "Preserve exact ownership");
    }

    bool TestAbandonment()
    {
        auto first = TCompletionChannel<int>::Create();
        auto second = TCompletionChannel<int>::Create();
        if (!Check(first && second, "Create independent channels"))
        {
            return false;
        }

        // Replacing an unfulfilled producer abandons its previous shared state.
        first->Producer = std::move(second->Producer);
        const auto ready = first->Observer.IsReady();
        if (!Check(ready && *ready && first->Observer.Wait(), "Abandoned state is ready"))
        {
            return false;
        }
        const auto abandoned = first->Observer.Consume();
        if (!Check(!abandoned && abandoned.error() == std::future_errc::broken_promise &&
                       Invalid(first->Observer.Consume()) && Invalid(second->Producer.Publish(1)),
                   "Abandonment is an observation error, consumed once") ||
            !Check(first->Producer.Publish(8).has_value(), "Replacement producer remains usable"))
        {
            return false;
        }
        const auto received = second->Observer.Consume();
        if (!Check(received && *received == 8, "Independent state survives"))
        {
            return false;
        }

        TCompletionObserver<void> observer;
        {
            auto channel = TCompletionChannel<void>::Create();
            if (!Check(channel.has_value(), "Create void channel"))
            {
                return false;
            }
            observer = std::move(channel->Observer);
        }
        const auto broken = observer.Consume();
        return Check(!broken && broken.error() == std::future_errc::broken_promise,
                     "Unfulfilled destructor abandons void state");
    }

    bool TestVoidAndBusinessOutcome()
    {
        TCompletionProducer<void> invalidProducer;
        TCompletionObserver<void> invalidObserver;
        auto completion = TCompletionChannel<void>::Create();
        auto outcome = TCompletionChannel<ue::TResult<int>>::Create();
        auto discarded = TCompletionChannel<int>::Create();
        if (!Check(completion && outcome && discarded && Invalid(invalidProducer.Publish()) &&
                       Invalid(invalidObserver.Consume()),
                   "Void and nested result channels") ||
            !Check(completion->Producer.Publish().has_value() &&
                       completion->Observer.Consume().has_value(),
                   "Void success") ||
            !Check(outcome->Producer
                       .Publish(ue::TResult<int>{
                           std::unexpected(std::make_error_code(std::errc::permission_denied))})
                       .has_value(),
                   "Publish business failure"))
        {
            return false;
        }
        const auto received = outcome->Observer.Consume();
        discarded->Observer = TCompletionObserver<int>{};
        return Check(received && !*received && received->error() == std::errc::permission_denied,
                     "Successful observation preserves business failure") &&
               Check(discarded->Producer.Publish(4).has_value(),
                     "Dropping observer does not cancel producer");
    }
    bool TestDeferred()
    {
        auto channel = TCompletionChannel<std::unique_ptr<int>>::Create();
        if (!Check(channel.has_value(), "Create deferred channel"))
        {
            return false;
        }

        std::latch entered{1};
        std::latch release{1};
        bool published = false;
        std::jthread worker{[producer = std::move(channel->Producer), &entered, &release,
                             &published, payload = std::make_unique<int>(91)]() mutable
                            {
                                entered.count_down();
                                release.wait();
                                published = producer.Publish(std::move(payload)).has_value();
                            }};

        entered.wait();
        const auto pending = channel->Observer.IsReady();
        const bool movedFrom = !channel->Producer.IsValid();
        // Always release the worker before any early return or join.
        release.count_down();
        const auto waited = channel->Observer.Wait();
        const auto result = channel->Observer.Consume();
        worker.join();
        return Check(pending && !*pending && movedFrom && waited && published && result &&
                         *result && **result == 91,
                     "Deferred ownership transfer across distinct threads");
    }

    bool TestDeferredFailureAndAbandonment()
    {
        auto outcome = TCompletionChannel<ue::TResult<int>>::Create();
        auto abandoned = TCompletionChannel<void>::Create();
        if (!Check(outcome && abandoned, "Create independent worker channels"))
        {
            return false;
        }

        bool published = false;
        std::jthread worker{[producer = std::move(outcome->Producer), &published]() mutable
                            {
                                published =
                                    producer
                                        .Publish(ue::TResult<int>{std::unexpected(
                                            std::make_error_code(std::errc::permission_denied))})
                                        .has_value();
                            }};
        const auto result = outcome->Observer.Consume();
        worker.join();

        std::jthread departing{[producer = std::move(abandoned->Producer)]() mutable
                               {
                                   // Destroy the moved endpoint in the worker body, not at thread
                                   // join.
                                   const auto owned = std::move(producer);
                                   static_cast<void>(owned);
                               }};
        const auto broken = abandoned->Observer.Consume();
        departing.join();
        return Check(published && result && !*result &&
                         result->error() == std::errc::permission_denied,
                     "Deferred business failure remains a successful observation") &&
               Check(!broken && broken.error() == std::future_errc::broken_promise,
                     "Worker abandonment is not cancellation");
    }

    bool TestTimedObservation()
    {
        using namespace ue::execution;
        const MonotonicDuration tick{1};
        const auto shortWait =
            std::chrono::duration_cast<MonotonicDuration>(std::chrono::milliseconds{1});
        TCompletionObserver<int> invalid;
        auto channel = TCompletionChannel<int>::Create();
        if (!Check(channel && Invalid(invalid.WaitUntil(Deadline::min())) &&
                       Invalid(invalid.WaitFor(MonotonicDuration::zero())),
                   "Invalid timed observers are refused"))
        {
            return false;
        }

        const auto negative = channel->Observer.WaitFor(-tick);
        const auto expired = channel->Observer.WaitUntil(Deadline::min());
        const auto zero = channel->Observer.WaitFor(MonotonicDuration::zero());
        const auto pending = channel->Observer.WaitFor(shortWait);
        if (!Check(!negative && negative.error() == std::errc::invalid_argument && !expired &&
                       expired.error() == std::errc::timed_out && !zero &&
                       zero.error() == std::errc::timed_out && !pending &&
                       pending.error() == std::errc::timed_out && channel->Observer.IsValid() &&
                       channel->Producer.IsValid(),
                   "Invalid durations and expired waits preserve the channel") ||
            !Check(channel->Producer.Publish(29).has_value(), "Publish after timeout"))
        {
            return false;
        }

        // Even a deadline in the past permits observing an already-ready state.
        const auto readyPast = channel->Observer.WaitUntil(Deadline::min());
        const auto readyMax = channel->Observer.WaitUntil(Deadline::max());
        const auto readyZero = channel->Observer.WaitFor(MonotonicDuration::zero());
        const auto badReady = channel->Observer.WaitFor(-tick);
        const auto result = channel->Observer.Consume();
        if (!Check(readyPast && readyMax && readyZero && !badReady &&
                       badReady.error() == std::errc::invalid_argument && result && *result == 29 &&
                       Invalid(channel->Observer.WaitFor(tick)) &&
                       Invalid(channel->Observer.WaitUntil(Deadline{})),
                   "Readiness wins over elapsed deadline, not invalid input"))
        {
            return false;
        }

        TCompletionObserver<void> observer;
        {
            auto abandoned = TCompletionChannel<void>::Create();
            if (!Check(abandoned.has_value(), "Create timed abandonment channel"))
            {
                return false;
            }
            observer = std::move(abandoned->Observer);
        }
        const auto ready = observer.WaitUntil(Deadline::min());
        const auto broken = observer.Consume();
        return Check(ready && !broken && broken.error() == std::future_errc::broken_promise,
                     "Timed readiness also covers abandoned producers");
    }

    bool TestCooperativeTimedCompletion()
    {
        using namespace ue::execution;
        auto source = CancellationSource::Create();
        auto channel = TCompletionChannel<ue::TResult<int>>::Create();
        ExecutionLifecycle lifecycle;
        if (!Check(source && channel && lifecycle.Accept() && lifecycle.Start(),
                   "Create independent cancellation, lifecycle and completion"))
        {
            return false;
        }

        std::latch entered{1};
        std::latch handle{1};
        std::latch handled{1};
        std::latch finish{1};
        bool acknowledged = false;
        bool published = false;
        const auto token = source->GetToken();
        std::jthread worker{[producer = std::move(channel->Producer), token, &entered, &handle,
                             &handled, &finish, &acknowledged, &published]() mutable
                            {
                                auto owned = std::move(producer);
                                CancellationAcknowledgement acknowledgement{token};
                                entered.count_down();
                                handle.wait();
                                const auto result = acknowledgement.Acknowledge();
                                acknowledged = result && *result;
                                handled.count_down();
                                finish.wait();
                                auto outcome =
                                    acknowledged
                                        ? ue::TResult<int>{std::unexpected(
                                              std::make_error_code(std::errc::operation_canceled))}
                                        : ue::TResult<int>{71};
                                published = owned.Publish(std::move(outcome)).has_value();
                            }};

        entered.wait();
        const auto timeout = channel->Observer.WaitFor(MonotonicDuration::zero());
        const bool noAutomaticStop = !token.stop_requested() && !lifecycle.IsTerminal();
        const auto requested = source->RequestStop();
        const auto pendingAfterRequest = channel->Observer.WaitUntil(Deadline::min());
        // Always release both gates before joining, even when assertions fail.
        handle.count_down();
        handled.wait();
        const bool handledWhileRunning = acknowledged && !lifecycle.IsTerminal();
        const auto pendingAfterAcknowledgement =
            channel->Observer.WaitFor(MonotonicDuration::zero());
        finish.count_down();
        worker.join();
        const auto ended = lifecycle.Terminate();
        const auto ready = channel->Observer.WaitUntil(Deadline::min());
        const auto outcome = channel->Observer.Consume();
        return Check(!timeout && timeout.error() == std::errc::timed_out && noAutomaticStop &&
                         requested && *requested && token.stop_requested() &&
                         !pendingAfterRequest &&
                         pendingAfterRequest.error() == std::errc::timed_out &&
                         handledWhileRunning && !pendingAfterAcknowledgement &&
                         pendingAfterAcknowledgement.error() == std::errc::timed_out && ended &&
                         lifecycle.IsTerminal() && published && ready && outcome && !*outcome &&
                         outcome->error() == std::errc::operation_canceled,
                     "Timeout, request, acknowledgement, termination and business outcome differ");
    }

    bool TestTimedDeferredSuccess()
    {
        using namespace ue::execution;
        auto channel = TCompletionChannel<void>::Create();
        if (!Check(channel.has_value(), "Create deferred timed channel"))
        {
            return false;
        }
        std::latch entered{1};
        std::latch release{1};
        bool published = false;
        std::jthread worker{
            [producer = std::move(channel->Producer), &entered, &release, &published]() mutable
            {
                auto owned = std::move(producer);
                entered.count_down();
                release.wait();
                published = owned.Publish().has_value();
            }};
        entered.wait();
        const auto pending = channel->Observer.WaitUntil(Deadline::min());
        release.count_down();
        const auto limit = std::chrono::duration_cast<MonotonicDuration>(std::chrono::seconds{30});
        const auto waited = channel->Observer.WaitFor(limit);
        worker.join();
        const auto consumed = channel->Observer.Consume();
        return Check(!pending && pending.error() == std::errc::timed_out && waited && published &&
                         consumed,
                     "A later bounded wait observes deferred success");
    }

    bool TestRepeatedPayloadLifetime()
    {
        constexpr unsigned int Repetitions = 1024;
        for (unsigned int iteration = 0; iteration < Repetitions; ++iteration)
        {
            std::weak_ptr<int> retained;
            {
                auto channel = TCompletionChannel<std::shared_ptr<int>>::Create();
                if (!Check(channel.has_value(), "Create repeated owning completion"))
                    return false;
                auto payload = std::make_shared<int>(73);
                retained = payload;
                if (!Check(channel->Producer.Publish(std::move(payload)) && !retained.expired(),
                           "Published ownership remains alive"))
                    return false;
                if (iteration % 2 == 0)
                {
                    const auto result = channel->Observer.Consume();
                    if (!Check(result && **result == 73, "Repeated completion consumes payload"))
                        return false;
                }
                // Otherwise destroy the observer without consuming the payload.
            }
            if (!Check(retained.expired(), "Completion releases final payload owner"))
                return false;
        }
        std::cout << "Repeated completion lifetime: " << Repetitions << " cycles OK\n";
        return true;
    }

} // namespace

int main()
{
    if (!TestImmediate() || !TestMoveOnly() || !TestAbandonment() ||
        !TestVoidAndBusinessOutcome() || !TestDeferred() || !TestDeferredFailureAndAbandonment() ||
        !TestTimedObservation() || !TestCooperativeTimedCompletion() || !TestTimedDeferredSuccess() ||
        !TestRepeatedPayloadLifetime())
    {
        return EXIT_FAILURE;
    }
    std::cout << "TCompletionProducer<int>: size=" << sizeof(TCompletionProducer<int>)
              << ", alignment=" << alignof(TCompletionProducer<int>) << " bytes\n";
    std::cout << "TCompletionObserver<int>: size=" << sizeof(TCompletionObserver<int>)
              << ", alignment=" << alignof(TCompletionObserver<int>) << " bytes\n";
    std::cout << "All completion tests passed.\n";
    return EXIT_SUCCESS;
}
