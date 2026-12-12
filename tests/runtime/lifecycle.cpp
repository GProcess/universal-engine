#include "check.hpp"

#include <new>
#include <string>
#include <thread>
#include <type_traits>

namespace {

using namespace runtime_test;
using namespace std::chrono_literals;

static_assert(!std::is_copy_constructible_v<Runtime> && !std::is_move_constructible_v<Runtime>);
static_assert(std::is_nothrow_destructible_v<Runtime>);
static_assert(RuntimeOptions{}.shutdown_timeout == 5000ms);

void construction() {
    check_error(make_runtime({0ms}, {}), ErrorCode::invalid_argument);
    check_error(make_runtime({-1ms}, {}), ErrorCode::invalid_argument);
    check_error(make_runtime({}, Entries(1)), ErrorCode::invalid_argument);

    int calls = 0;
    std::weak_ptr<int> owned;
    const auto compose = [&] {
        Entries entries;
        auto lifetime = std::make_shared<int>();
        owned = lifetime;
        add(
            entries,
            [&, lifetime](auto) {
                ++calls;
                return Result<void>{};
            },
            [&](const auto&) {
                ++calls;
                return Result<void>{};
            });
        return entries;
    };

    auto invalid = compose();
    invalid.front().requirement = static_cast<ComponentRequirement>(99);
    check_error(make_runtime({}, std::move(invalid)), ErrorCode::invalid_argument);
    check(owned.expired());
    {
        auto unused = create(compose());
        check(!owned.expired() && calls == 0);
    }
    check(owned.expired() && calls == 0);
    {
        auto early = create(compose());
        auto other = create();
        check(other->start() == StartOutcome::running);
        check(early->request_stop() == StopRequestOutcome::accepted);
        check_state(early->snapshot(), RuntimeState::stopped, true);
        check(early->request_stop() == StopRequestOutcome::already_terminal);
        check_error(early->start(), ErrorCode::invalid_state);
        check(early->finish_stop().has_value());
        check_state(other->snapshot(), RuntimeState::running, false);
    }
    check(owned.expired() && calls == 0);
}

void normal_path() {
    auto runtime = create();
    check_error(runtime->wait_for_stop_request(), ErrorCode::invalid_state);
    check_error(runtime->finish_stop(), ErrorCode::invalid_state);
    check(runtime->start() == StartOutcome::running);
    check_error(runtime->start(), ErrorCode::invalid_state);
    check_error(runtime->finish_stop(), ErrorCode::invalid_state);
    check_state(runtime->snapshot(), RuntimeState::running, false);
    check(runtime->request_stop() == StopRequestOutcome::accepted);
    check(runtime->request_stop() == StopRequestOutcome::already_requested);
    check_error(runtime->start(), ErrorCode::invalid_state);
    const auto stopping = runtime->wait_for_stop_request();
    check(stopping.has_value());
    check_state(*stopping, RuntimeState::stopping, true);
    check(runtime->finish_stop().has_value());
    check(runtime->finish_stop().has_value());
    check_error(runtime->start(), ErrorCode::invalid_state);
    check(runtime->request_stop() == StopRequestOutcome::already_terminal);
    const auto stopped = runtime->wait_for_stop_request();
    check(stopped.has_value());
    check_state(*stopped, RuntimeState::stopped, true);
    const auto details = runtime->diagnostics();
    check(details && !details->terminal_error && !details->terminal_component_index &&
          details->optional_failures.empty());
}

Error detailed(ErrorCode code) {
    Error error{code, NativeError{NativeErrorDomain::win32, 0xf0000001u}};
    check(error.try_set_message("Component could not acquire its resource"));
    check(error.try_set_operation("acquire_resource"));
    return error;
}

void check_detail(const Error& error, ErrorCode code) {
    const auto native = error.native_error();
    check(error.code() == code && native && native->domain == NativeErrorDomain::win32 &&
          native->value == 0xf0000001u && error.operation() == "acquire_resource" &&
          error.message() == "Component could not acquire its resource");
}

void ordering(bool rollback) {
    std::string trace;
    Entries entries;
    Runtime* observer = nullptr;
    for (char name : std::string{"abcdef"}) {
        const auto requirement = name == 'a' || name == 'f' ? ComponentRequirement::essential
                                                            : ComponentRequirement::optional;
        add(
            entries,
            [&, name](auto) -> Result<void> {
                trace += name;
                if (name == 'b' || name == 'd') {
                    return std::unexpected{detailed(ErrorCode::unavailable)};
                }
                if (name == 'f' && rollback) {
                    return std::unexpected{detailed(ErrorCode::permission_denied)};
                }
                return {};
            },
            [&, name](const auto&) -> Result<void> {
                trace += '-';
                trace += name;
                check_state(observer->snapshot(), RuntimeState::stopping, !rollback);
                check(observer->request_stop() == StopRequestOutcome::already_requested);
                check_error(observer->finish_stop(), ErrorCode::invalid_state);
                if (name == 'f') {
                    return {};
                }
                if (name == 'e') {
                    return std::unexpected{detailed(ErrorCode::unsupported)};
                }
                return failure(ErrorCode::internal_error);
            },
            requirement);
    }
    if (rollback) {
        add(entries, [&](auto) {
            trace += 'g';
            return Result<void>{};
        });
    }
    auto runtime = create(std::move(entries));
    observer = runtime.get();
    const auto code = rollback ? ErrorCode::permission_denied : ErrorCode::unsupported;
    const auto result = runtime->start();
    if (rollback) {
        check_error(result, code);
        check_detail(result.error(), code);
    } else {
        check(result == StartOutcome::running && trace == "abcdef");
        check(runtime->request_stop() == StopRequestOutcome::accepted);
        check_error(runtime->finish_stop(), code);
    }

    const auto again = runtime->finish_stop();
    check_error(again, code);
    check_detail(again.error(), code);
    check_error(runtime->start(), ErrorCode::invalid_state);
    check(runtime->request_stop() == StopRequestOutcome::already_terminal);
    const auto observed = runtime->wait_for_stop_request();
    check(observed.has_value());
    check_state(*observed, RuntimeState::failed, !rollback, code);
    const auto diagnostics = runtime->diagnostics();
    runtime.reset();

    check(trace == (rollback ? "abcdef-e-c-a" : "abcdef-f-e-c-a"));
    check(diagnostics && diagnostics->terminal_error &&
          diagnostics->terminal_component_index == (rollback ? 5u : 4u));
    check_detail(*diagnostics->terminal_error, code);
    const auto& failures = diagnostics->optional_failures;
    check(failures.size() == 2 && failures[0].index == 1 && failures[1].index == 3);
    for (const auto& item : failures) {
        check_detail(item.error, ErrorCode::unavailable);
    }
}

void optional_failure() {
    Entries entries;
    add(
        entries, [](auto) { return std::unexpected{detailed(ErrorCode::unavailable)}; },
        [](const auto&) { return failure(ErrorCode::internal_error); },
        ComponentRequirement::optional);
    auto runtime = create(std::move(entries));
    check(runtime->start() == StartOutcome::running);
    check(runtime->request_stop() == StopRequestOutcome::accepted);
    check(runtime->finish_stop().has_value());
    const auto details = runtime->diagnostics();
    check(details && !details->terminal_error && details->optional_failures.size() == 1 &&
          details->optional_failures.front().index == 0);
    check_detail(details->optional_failures.front().error, ErrorCode::unavailable);
}

void real_deadline() {
    Entries entries;
    bool stopped = false;
    add(
        entries, [](auto) { return Result<void>{}; },
        [&](const ShutdownContext& context) {
            std::this_thread::sleep_until(context.deadline);
            stopped = true;
            return Result<void>{};
        });
    auto runtime = create(std::move(entries), {2ms});
    check(runtime->start() == StartOutcome::running);
    check(runtime->request_stop() == StopRequestOutcome::accepted);
    check_error(runtime->finish_stop(), ErrorCode::timeout);
    check(stopped);
}

void fallback(bool request_first) {
    std::string trace;
    Entries entries;
    for (char name : std::string{"abc"}) {
        add(
            entries, [](auto) { return Result<void>{}; },
            [&, name](const auto&) {
                trace += name;
                return failure(ErrorCode::unavailable);
            });
    }
    auto runtime = create(std::move(entries));
    check(runtime->start() == StartOutcome::running);
    if (request_first) {
        check(runtime->request_stop() == StopRequestOutcome::accepted);
    }
    runtime.reset();
    check(trace == "cba");
}

void exceptions(bool during_start, bool allocation) {
    int stops = 0;
    Entries entries;
    const auto raise = [&] {
        if (allocation) {
            throw std::bad_alloc{};
        }
        throw 42;
    };
    add(
        entries, [](auto) { return Result<void>{}; },
        [&](const auto&) {
            ++stops;
            return Result<void>{};
        });
    add(
        entries,
        [&](auto) {
            if (during_start) {
                raise();
            }
            return Result<void>{};
        },
        [&](const auto&) -> Result<void> {
            ++stops;
            raise();
            return {};
        },
        ComponentRequirement::optional);
    auto runtime = create(std::move(entries));
    const auto expected = allocation ? ErrorCode::resource_exhausted : ErrorCode::internal_error;
    if (during_start) {
        check_error(runtime->start(), expected);
    } else {
        check(runtime->start() == StartOutcome::running);
        check(runtime->request_stop() == StopRequestOutcome::accepted);
    }
    check_error(runtime->finish_stop(), expected);
    check_state(runtime->snapshot(), RuntimeState::failed, !during_start, expected);
    const auto details = runtime->diagnostics();
    check(details && details->terminal_component_index == 1 && details->terminal_error &&
          details->terminal_error->message().empty() && details->optional_failures.empty());
    check(stops == (during_start ? 1 : 2));
}

} // namespace

int main() {
    construction();
    normal_path();
    optional_failure();
    real_deadline();
    for (bool mode : {false, true}) {
        ordering(mode);
        fallback(mode);
        exceptions(mode, true);
        exceptions(mode, false);
    }
}
