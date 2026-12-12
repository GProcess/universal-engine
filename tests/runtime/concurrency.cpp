#include "check.hpp"

#include <array>
#include <atomic>
#include <barrier>
#include <latch>
#include <string>
#include <thread>

namespace {

using namespace runtime_test;

void reject_driver(Runtime& runtime) {
    check_error(runtime.start(), ErrorCode::invalid_state);
    check_error(runtime.wait_for_stop_request(), ErrorCode::invalid_state);
    check_error(runtime.finish_stop(), ErrorCode::invalid_state);
}

enum class Response { late_success, cancelled, late_registration, failure };

void interrupt(Response response) {
    std::latch admitted{1}, resume{1}, cleaning{1}, release{1};
    std::atomic<int> callbacks{};
    std::string trace;
    Entries entries;
    Runtime* observer = nullptr;
    add(
        entries,
        [&](auto) {
            trace += 'a';
            return Result<void>{};
        },
        [&](const auto&) {
            trace += 'A';
            cleaning.count_down();
            release.wait();
            return Result<void>{};
        });
    add(
        entries,
        [&](auto) {
            trace += 'b';
            return failure(ErrorCode::unavailable);
        },
        [](const auto&) {
            check(false);
            return Result<void>{};
        },
        ComponentRequirement::optional);
    add(
        entries,
        [&](std::stop_token token) -> Result<void> {
            trace += 'c';
            check_state(observer->snapshot(), RuntimeState::starting, false);
            reject_driver(*observer);
            const auto callback = [&]() noexcept {
                check_state(observer->snapshot(), RuntimeState::stopping, true);
                ++callbacks;
            };
            if (response == Response::late_registration) {
                admitted.count_down();
                resume.wait();
                std::stop_callback registered{token, callback};
                check(callbacks == 1 && token.stop_requested());
                return failure(ErrorCode::cancelled);
            }

            std::stop_callback registered{token, callback};
            admitted.count_down();
            resume.wait();
            check(token.stop_requested());
            if (response == Response::failure) {
                return failure(ErrorCode::permission_denied);
            }
            if (response == Response::cancelled) {
                return failure(ErrorCode::cancelled);
            }
            return {};
        },
        [&](const auto&) {
            trace += 'C';
            return Result<void>{};
        });
    add(entries, [&](auto) {
        trace += 'd';
        return Result<void>{};
    });

    auto runtime = create(std::move(entries));
    observer = runtime.get();
    const bool fails = response == Response::failure;
    std::jthread driver{[&] {
        const auto result = runtime->start();
        if (fails) {
            check_error(result, ErrorCode::permission_denied);
        } else {
            check(result == StartOutcome::stopped);
        }
    }};

    admitted.wait();
    reject_driver(*runtime);
    const auto partial = runtime->diagnostics();
    check(partial && partial->optional_failures.size() == 1 &&
          partial->optional_failures.front().index == 1 && !partial->terminal_error);
    check(runtime->request_stop() == StopRequestOutcome::accepted);
    check(callbacks == (response == Response::late_registration ? 0 : 1));
    check_state(runtime->snapshot(), RuntimeState::stopping, true);
    reject_driver(*runtime);
    resume.count_down();
    cleaning.wait();
    check_state(runtime->snapshot(), RuntimeState::stopping, true);
    const auto during = runtime->diagnostics();
    check(during && during->terminal_error.has_value() == fails &&
          during->optional_failures.size() == 1);
    if (fails) {
        check(during->terminal_component_index == 2 &&
              during->terminal_error->code() == ErrorCode::permission_denied);
    }
    reject_driver(*runtime);
    check(runtime->request_stop() == StopRequestOutcome::already_requested);
    release.count_down();
    driver.join();
    check(callbacks == 1 && trace == (response == Response::late_success ? "abcCA" : "abcA"));
    if (fails) {
        check_state(runtime->snapshot(), RuntimeState::failed, true, ErrorCode::permission_denied);
    } else {
        check_state(runtime->snapshot(), RuntimeState::stopped, true);
    }
}

void callback_wakes_driver() {
    std::latch ready{1}, wake{1};
    std::atomic<bool> complete{};
    Entries entries;
    add(
        entries, [](auto) { return Result<void>{}; },
        [&](const auto&) {
            check(complete.load());
            return Result<void>{};
        });
    add(entries, [&](std::stop_token token) {
        std::stop_callback registered{token, [&]() noexcept {
                                          wake.count_down();
                                          complete = true;
                                      }};
        ready.count_down();
        wake.wait();
        // The driver can reach registration destruction while dispatch is still in flight.
        return failure(ErrorCode::cancelled);
    });
    auto runtime = create(std::move(entries));
    std::jthread driver{[&] { check(runtime->start() == StartOutcome::stopped); }};
    ready.wait();
    check(runtime->request_stop() == StopRequestOutcome::accepted);
    driver.join();
    check_state(runtime->snapshot(), RuntimeState::stopped, true);
}

void unsolicited_cancel() {
    Entries entries;
    add(entries, [](std::stop_token token) {
        check(!token.stop_requested());
        return failure(ErrorCode::cancelled);
    });
    auto runtime = create(std::move(entries));
    check_error(runtime->start(), ErrorCode::cancelled);
    check_state(runtime->snapshot(), RuntimeState::failed, false, ErrorCode::cancelled);
}

void simultaneous_requests() {
    auto runtime = create();
    check(runtime->start() == StartOutcome::running);
    std::array<std::jthread, 8> threads;
    std::barrier gate{static_cast<std::ptrdiff_t>(threads.size())};
    std::atomic<int> accepted{};
    for (auto& thread : threads) {
        thread = std::jthread{[&] {
            gate.arrive_and_wait();
            const auto outcome = runtime->request_stop();
            if (outcome == StopRequestOutcome::accepted) {
                ++accepted;
            } else {
                check(outcome == StopRequestOutcome::already_requested);
            }
        }};
    }
    for (auto& thread : threads) {
        thread.join();
    }
    check(accepted == 1);
    check_state(runtime->snapshot(), RuntimeState::stopping, true);
    check(runtime->finish_stop().has_value());
}

void wait_and_handoff() {
    auto runtime = create();
    check(runtime->start() == StartOutcome::running);
    // Only the rejected waiter requests stop, proving the other already owns the driver.
    std::atomic<int> rejected{};
    const auto wait = [&] {
        const auto result = runtime->wait_for_stop_request();
        if (!result) {
            check_error(result, ErrorCode::invalid_state);
            ++rejected;
            check(runtime->request_stop() == StopRequestOutcome::accepted);
        } else {
            check_state(*result, RuntimeState::stopping, true);
        }
    };
    std::jthread first{wait};
    std::jthread second{wait};
    first.join();
    second.join();
    check(rejected == 1);
    const auto immediate = runtime->wait_for_stop_request();
    check(immediate.has_value());
    check_state(*immediate, RuntimeState::stopping, true);
    std::jthread finisher{[&] { check(runtime->finish_stop().has_value()); }};
    finisher.join();
    check_state(runtime->snapshot(), RuntimeState::stopped, true);
}

} // namespace

int main() {
    interrupt(Response::late_success);
    interrupt(Response::cancelled);
    interrupt(Response::late_registration);
    interrupt(Response::failure);
    callback_wakes_driver();
    unsolicited_cancel();
    simultaneous_requests();
    wait_and_handoff();
}
