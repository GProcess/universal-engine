#include "check.hpp"

#include "runtime_time.hpp"

namespace universal::runtime_detail {

static Clock::time_point current;

Clock::time_point now() noexcept {
    return current;
}

} // namespace universal::runtime_detail

namespace {

using namespace runtime_test;
using namespace std::chrono;
using runtime_detail::Clock;
using runtime_detail::current;

void boundaries() {
    constexpr auto maximum = duration_cast<milliseconds>(Clock::duration::max());
    check(make_runtime({maximum}, {}).has_value());
    check_error(make_runtime({maximum + 1ms}, {}), ErrorCode::invalid_argument);
    check_error(make_runtime({milliseconds::max()}, {}), ErrorCode::invalid_argument);

    constexpr auto limit = Clock::time_point::max();
    constexpr auto budget = *runtime_detail::budget_for(10ms);
    static_assert(runtime_detail::deadline_at(limit, budget) == limit);
    static_assert(runtime_detail::deadline_at(limit - budget, budget) == limit);
    static_assert(runtime_detail::deadline_at(limit - budget + Clock::duration{1}, budget) ==
                  limit);
    static_assert(runtime_detail::deadline_at(Clock::time_point{}, budget).time_since_epoch() ==
                  budget);
}

void expired_before_cleanup(int count) {
    Entries entries;
    std::vector<Clock::time_point> deadlines;
    for (int i = 0; i < count; ++i) {
        add(
            entries, [](auto) { return Result<void>{}; },
            [&](const ShutdownContext& context) {
                deadlines.push_back(context.deadline);
                return failure(ErrorCode::unavailable);
            });
    }
    auto runtime = create(std::move(entries), {2ms});
    check(runtime->start() == StartOutcome::running);
    const auto expected = current + 2ms;
    check(runtime->request_stop() == StopRequestOutcome::accepted);
    current = expected;
    check(runtime->request_stop() == StopRequestOutcome::already_requested);
    check_state(runtime->snapshot(), RuntimeState::stopping, true);
    check_error(runtime->finish_stop(), ErrorCode::timeout);
    check_state(runtime->snapshot(), RuntimeState::failed, true, ErrorCode::timeout);
    const auto details = runtime->diagnostics();
    check(details && !details->terminal_component_index && details->terminal_error &&
          details->terminal_error->code() == ErrorCode::timeout);
    check(deadlines.size() == static_cast<std::size_t>(count));
    for (const auto deadline : deadlines) {
        check(deadline == expected);
    }
}

void final_stop(bool returns_error) {
    Entries entries;
    bool entered_before_deadline = false;
    add(
        entries, [](auto) { return Result<void>{}; },
        [&](const ShutdownContext& context) -> Result<void> {
            entered_before_deadline = current < context.deadline;
            current = context.deadline;
            if (returns_error) {
                return failure(ErrorCode::unavailable);
            }
            return {};
        });
    auto runtime = create(std::move(entries), {50ms});
    check(runtime->start() == StartOutcome::running);
    check(runtime->request_stop() == StopRequestOutcome::accepted);
    check_error(runtime->finish_stop(),
                returns_error ? ErrorCode::unavailable : ErrorCode::timeout);
    check(entered_before_deadline);
}

void rollback_and_fallback(bool rollback) {
    Entries entries;
    int stops = 0;
    auto expected = current + 5000ms;
    for (int i = 0; i < 2; ++i) {
        add(
            entries, [](auto) { return Result<void>{}; },
            [&](const ShutdownContext& context) {
                check(context.deadline == expected);
                current = expected + 1ms;
                ++stops;
                return failure(ErrorCode::internal_error);
            });
    }
    if (rollback) {
        add(entries, [&](auto) {
            current += 10ms;
            expected += 10ms;
            return failure(ErrorCode::unavailable);
        });
    }
    auto runtime = create(std::move(entries));
    if (rollback) {
        check_error(runtime->start(), ErrorCode::unavailable);
        check_state(runtime->snapshot(), RuntimeState::failed, false, ErrorCode::unavailable);
    } else {
        check(runtime->start() == StartOutcome::running);
        check(runtime->request_stop() == StopRequestOutcome::accepted);
        current += 1ms;
    }
    runtime.reset();
    check(stops == 2);
}

void delayed_start(bool fails) {
    Runtime* observer = nullptr;
    Entries entries;
    int stops = 0;
    add(
        entries,
        [&](std::stop_token token) -> Result<void> {
            check(observer->request_stop() == StopRequestOutcome::accepted);
            check(token.stop_requested());
            current += 2ms;
            if (fails) {
                return failure(ErrorCode::permission_denied);
            }
            return {};
        },
        [&](const ShutdownContext& context) {
            check(current == context.deadline);
            ++stops;
            return Result<void>{};
        });
    auto runtime = create(std::move(entries), {2ms});
    observer = runtime.get();
    check_error(runtime->start(), fails ? ErrorCode::permission_denied : ErrorCode::timeout);
    check(stops == (fails ? 0 : 1));
}

} // namespace

int main() {
    boundaries();
    expired_before_cleanup(0);
    expired_before_cleanup(3);
    final_stop(false);
    final_stop(true);
    rollback_and_fallback(false);
    rollback_and_fallback(true);
    delayed_start(false);
    delayed_start(true);
}
