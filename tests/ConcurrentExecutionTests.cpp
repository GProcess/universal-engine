#include "Check.hpp"

#include <ue/execution/Cancellation.hpp>
#include <ue/execution/Completion.hpp>
#include <ue/execution/ConditionWait.hpp>
#include <ue/execution/ExecutionLifecycle.hpp>
#include <ue/execution/ExecutionWorker.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <expected>
#include <iostream>
#include <latch>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using namespace ue::execution;

    struct SMoveOnly
    {
        SMoveOnly() = default;
        SMoveOnly(SMoveOnly&&) noexcept = default;
        void operator()(std::stop_token) & noexcept
        {
        }
    };

    struct SThrowingMove
    {
        SThrowingMove(SThrowingMove&&) noexcept(false);
        void operator()(std::stop_token) noexcept;
    };

    struct SRvalueOnly
    {
        void operator()(std::stop_token) && noexcept;
    };

    template <typename T>
    concept CCanStart =
        requires(T&& callable) { ExecutionWorker::Start(std::forward<T>(callable)); };

    static_assert(std::is_nothrow_default_constructible_v<ExecutionWorker>);
    static_assert(std::is_nothrow_move_constructible_v<ExecutionWorker>);
    static_assert(!std::is_move_assignable_v<ExecutionWorker>);
    static_assert(!std::is_copy_constructible_v<ExecutionWorker>);
    static_assert(!std::is_copy_assignable_v<ExecutionWorker>);
    static_assert(CCanStart<SMoveOnly>);
    static_assert(!CCanStart<SMoveOnly&>);
    static_assert(!CCanStart<SThrowingMove>);
    static_assert(!CCanStart<SRvalueOnly>);
    static_assert(!CCanStart<decltype([](std::stop_token) {})>);
    static_assert(!CCanStart<decltype([](std::stop_token) noexcept { return 1; })>);
    static_assert(!CCanStart<decltype([]() noexcept {})>);
    static_assert(CConditionPredicate<decltype([]() noexcept { return true; })>);
    static_assert(!CConditionPredicate<decltype([]() { return true; })>);
    static_assert(!CConditionPredicate<decltype([]() noexcept { return 1; })>);

    using ue::tests::Check;

    template <typename T> bool Invalid(const ue::TResult<T>& result)
    {
        return !result && result.error() == ue::make_error_code(ue::EErrorCode::InvalidState);
    }

    bool IsError(const ue::TResult<void>& result, std::errc error)
    {
        return !result && result.error() == error;
    }

    bool TestEmptyAndJoin()
    {
        ExecutionWorker empty;
        if (!Check(!empty.IsJoinable() && !empty.GetToken().stop_possible() &&
                       Invalid(empty.RequestStop()) && Invalid(empty.Join()),
                   "Empty worker refuses stop and join"))
        {
            return false;
        }

        auto qualified = ExecutionWorker::Start(SMoveOnly{});
        if (!Check(qualified && qualified->Join(), "Lvalue-qualified callable executes"))
        {
            return false;
        }

        int value = 0;
        bool stopped = true;
        auto started = ExecutionWorker::Start(
            [owned = std::make_unique<int>(73), &value, &stopped](std::stop_token token) noexcept
            {
                value = *owned;
                stopped = token.stop_requested();
            });
        if (!Check(started.has_value(), "Create move-only callable worker"))
        {
            return false;
        }
        const auto token = started->GetToken();
        ExecutionWorker worker{std::move(*started)};
        const bool moved = !started->IsJoinable() && !started->GetToken().stop_possible() &&
                           Invalid(started->RequestStop()) && Invalid(started->Join()) &&
                           worker.IsJoinable() && worker.GetToken() == token &&
                           token.stop_possible();
        const auto joined = worker.Join();
        return Check(moved && joined && value == 73 && !stopped && !token.stop_requested() &&
                         !worker.IsJoinable() && !worker.GetToken().stop_possible() &&
                         Invalid(worker.RequestStop()) && Invalid(worker.Join()),
                     "Move ownership and join publish writes without requesting stop");
    }

    bool TestStopAndDestruction()
    {
        std::mutex mutex;
        std::condition_variable_any condition;
        std::latch entered{1};
        bool handled = false;
        auto worker = ExecutionWorker::Start(
            [&](std::stop_token token) noexcept
            {
                std::unique_lock lock{mutex};
                entered.count_down();
                handled = !condition.wait(lock, token, []() noexcept { return false; }) &&
                          token.stop_requested();
            });
        if (!Check(worker.has_value(), "Start cooperative worker"))
        {
            return false;
        }
        entered.wait();
        {
            const std::lock_guard lock{mutex};
        }
        const auto token = worker->GetToken();
        const auto first = worker->RequestStop();
        const auto repeated = worker->RequestStop();
        const auto joined = worker->Join();
        if (!Check(first && *first && repeated && !*repeated && joined && handled &&
                       token.stop_requested(),
                   "Explicit stop is monotonic and separate from join"))
        {
            return false;
        }

        bool destroyed = false;
        std::stop_token retained;
        {
            auto scoped = ExecutionWorker::Start(
                [&](std::stop_token stop) noexcept
                {
                    std::unique_lock lock{mutex};
                    destroyed = !condition.wait(lock, stop, []() noexcept { return false; }) &&
                                stop.stop_requested();
                });
            if (!Check(scoped.has_value(), "Start scoped worker"))
            {
                return false;
            }
            retained = scoped->GetToken();
        }
        return Check(destroyed && retained.stop_requested(),
                     "Destructor requests stop and joins before referenced data expires");
    }

    bool TestImmediateWait()
    {
        std::mutex mutex;
        std::condition_variable_any condition;
        const auto ready = []() noexcept { return true; };
        const auto pending = []() noexcept { return false; };
        std::unique_lock<std::mutex> empty;
        std::unique_lock unlocked{mutex, std::defer_lock};
        if (!Check(Invalid(WaitForCondition(condition, empty, {}, {}, ready)) &&
                       Invalid(WaitForCondition(condition, unlocked, {}, {}, ready)),
                   "Wait rejects absent or unowned lock"))
        {
            return false;
        }
        unlocked.lock();
        std::stop_source source;
        const bool requested = source.request_stop();
        const auto token = source.get_token();
        const auto now = MonotonicClock::now();
        const OptionalDeadline expired{now};
        const auto success = WaitForCondition(condition, unlocked, token, expired, ready);
        const auto canceled = WaitForCondition(condition, unlocked, token, expired, pending);
        const auto timeout = WaitForCondition(condition, unlocked, {}, expired, pending);
        const auto reused = WaitForCondition(condition, unlocked, {}, {}, ready);
        const auto limit = MakeDeadline(
            MonotonicClock::now(),
            std::chrono::duration_cast<MonotonicDuration>(std::chrono::milliseconds{1}));
        if (!Check(limit.has_value(), "Construct positive wait deadline"))
        {
            return false;
        }
        const auto elapsed =
            WaitForCondition(condition, unlocked, {}, OptionalDeadline{*limit}, pending);
        return Check(requested && success && IsError(canceled, std::errc::operation_canceled) &&
                         IsError(timeout, std::errc::timed_out) && reused &&
                         IsError(elapsed, std::errc::timed_out) &&
                         IsExpired(*limit, MonotonicClock::now()) && unlocked.owns_lock(),
                     "Ready wins over stop and expiry; stop wins over expiry; wait is reusable");
    }

    bool TestNotification()
    {
        std::mutex mutex;
        std::condition_variable_any condition;
        std::latch entered{1};
        std::latch observed{1};
        bool enteredOnce = false;
        bool probe = false;
        bool observedOnce = false;
        bool ready = false;
        bool succeeded = false;
        auto worker = ExecutionWorker::Start(
            [&](std::stop_token token) noexcept
            {
                std::unique_lock lock{mutex};
                const auto predicate = [&]() noexcept
                {
                    if (!enteredOnce)
                    {
                        enteredOnce = true;
                        entered.count_down();
                    }
                    if (probe && !observedOnce)
                    {
                        observedOnce = true;
                        observed.count_down();
                    }
                    return ready;
                };
                succeeded = WaitForCondition(condition, lock, token, {}, predicate).has_value() &&
                            lock.owns_lock();
            });
        if (!Check(worker.has_value(), "Start condition observer"))
        {
            return false;
        }
        entered.wait();
        {
            const std::lock_guard lock{mutex};
            probe = true;
            condition.notify_all();
        }
        // A notification with a false predicate must not complete the wait.
        // The next predicate observation acknowledges this deliberate probe.
        observed.wait();
        {
            const std::lock_guard lock{mutex};
            ready = true;
            condition.notify_all();
        }
        const auto joined = worker->Join();
        return Check(joined && observedOnce && succeeded,
                     "False notification is ignored and later condition succeeds");
    }

    bool TestComposition()
    {
        auto channel = TCompletionChannel<ue::TResult<int>>::Create();
        ExecutionLifecycle lifecycle;
        std::mutex mutex;
        std::condition_variable_any condition;
        std::latch entered{1};
        bool published = false;
        if (!Check(channel && lifecycle.Accept(), "Prepare explicit execution and result"))
        {
            return false;
        }
        auto worker = ExecutionWorker::Start(
            [producer = std::move(channel->Producer), &lifecycle, &mutex, &condition, &entered,
             &published](std::stop_token token) mutable noexcept
            {
                std::unique_lock lock{mutex};
                const auto running = lifecycle.Start();
                entered.count_down();
                const auto wait =
                    WaitForCondition(condition, lock, token, {}, []() noexcept { return false; });
                CancellationAcknowledgement acknowledgement{token};
                const auto accepted = acknowledgement.Acknowledge();
                lock.unlock();
                auto outcome =
                    running && IsError(wait, std::errc::operation_canceled) && accepted && *accepted
                        ? ue::TResult<int>{std::unexpected(
                              std::make_error_code(std::errc::operation_canceled))}
                        : ue::TResult<int>{17};
                published = producer.Publish(std::move(outcome)).has_value();
            });
        if (!Check(worker.has_value(), "Start composed execution"))
        {
            return false;
        }
        entered.wait();
        bool running = false;
        {
            const std::lock_guard lock{mutex};
            running = lifecycle.State() == EExecutionState::Running;
        }
        const auto requested = worker->RequestStop();
        const auto joined = worker->Join();
        if (!Check(joined.has_value(), "Observe actual native termination"))
        {
            return false;
        }
        const auto outcome = channel->Observer.Consume();
        const bool independent = lifecycle.State() == EExecutionState::Running;
        const auto terminated = lifecycle.Terminate();
        return Check(running && requested && *requested && published && outcome && !*outcome &&
                         outcome->error() == std::errc::operation_canceled && independent &&
                         terminated && lifecycle.IsTerminal(),
                     "Waiting, acknowledgement, business outcome and lifecycle remain distinct");
    }
    bool TestCapturedOwnerLifetime()
    {
        constexpr unsigned int Repetitions = 256;
        for (unsigned int iteration = 0; iteration < Repetitions; ++iteration)
        {
            std::weak_ptr<int> retained;
            {
                auto payload = std::make_shared<int>(73);
                retained = payload;
                std::latch entered{1};
                std::latch release{1};
                bool correct = false;
                auto worker = ExecutionWorker::Start(
                    [owned = std::move(payload), &entered, &release,
                     &correct](std::stop_token) noexcept
                    {
                        entered.count_down();
                        release.wait();
                        correct = *owned == 73;
                    });
                if (!Check(worker.has_value(), "Create repeated owning worker"))
                    return false;
                entered.wait();
                const bool alive = !retained.expired();
                release.count_down();
                const auto joined = worker->Join();
                if (!Check(alive && joined && correct, "Worker owns callable through join"))
                    return false;
            }
            if (!Check(retained.expired(), "Joined worker releases final callable owner"))
                return false;
        }
        std::cout << "Repeated captured owner lifetime: " << Repetitions << " cycles OK\n";
        return true;
    }
} // namespace

int main()
{
    if (!TestEmptyAndJoin() || !TestStopAndDestruction() || !TestImmediateWait() ||
        !TestNotification() || !TestComposition() || !TestCapturedOwnerLifetime())
    {
        return EXIT_FAILURE;
    }
    // Repeat actual cooperative termination, destruction and composition paths.
    // The existing latches and condition predicates, not sleeps, establish order.
    constexpr unsigned int Repetitions = 128;
    for (unsigned int iteration = 0; iteration < Repetitions; ++iteration)
    {
        if (!TestStopAndDestruction() || !TestComposition())
        {
            std::cerr << "Repeated lifecycle iteration: " << iteration << '\n';
            return EXIT_FAILURE;
        }
    }
    std::cout << "Repeated cooperative lifecycle: " << Repetitions << " cycles OK\n";
    std::cout << "Concurrent execution: OK\n";
    return EXIT_SUCCESS;
}
