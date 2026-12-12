#include "check.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>
#include <string>

namespace {

constinit thread_local std::size_t fail_at_size = 0;

} // namespace

// This single-threaded executable fails one ordinary scalar allocation of at least the given size.
void* operator new(std::size_t size) {
    if (fail_at_size != 0 && size >= fail_at_size) {
        fail_at_size = 0;
        throw std::bad_alloc{};
    }
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}

void operator delete(void* memory) noexcept {
    std::free(memory);
}

void operator delete(void* memory, std::size_t) noexcept {
    std::free(memory);
}

int main() {
    using namespace runtime_test;

    Entries entries;
    int stops = 0;
    for (int i = 0; i < 128; ++i) {
        add(
            entries, [](auto) { return Result<void>{}; },
            [&](const auto&) {
                ++stops;
                return Result<void>{};
            });
    }
    fail_at_size = entries.size() * sizeof(std::size_t);
    check_error(make_runtime({}, std::move(entries)), ErrorCode::resource_exhausted);
    check(fail_at_size == 0 && stops == 0);

    const std::string message(2048, 'x');
    Entries components;
    add(
        components, [](auto) { return Result<void>{}; },
        [&](const auto&) {
            ++stops;
            return failure(ErrorCode::internal_error);
        });
    add(components, [&](auto) {
        Error error{ErrorCode::unavailable,
                    NativeError{NativeErrorDomain::posix_errno, 0x80000001u}};
        check(error.try_set_message(message) && error.try_set_operation("prepare"));
        // Target the outward text copy, leaving any small Debug STL proxies alone.
        fail_at_size = message.size();
        return std::unexpected{std::move(error)};
    });
    auto runtime = create(std::move(components));
    const auto result = runtime->start();
    check_error(result, ErrorCode::unavailable);
    const auto native = result.error().native_error();
    check(fail_at_size == 0 && stops == 1 && result.error().message().empty() && native &&
          native->domain == NativeErrorDomain::posix_errno && native->value == 0x80000001u);
    check_state(runtime->snapshot(), RuntimeState::failed, false, ErrorCode::unavailable);

    fail_at_size = message.size();
    check_error(runtime->diagnostics(), ErrorCode::resource_exhausted);
    check(fail_at_size == 0);
    const auto retry = runtime->diagnostics();
    check(retry && retry->terminal_component_index == 1 && retry->terminal_error &&
          retry->terminal_error->message() == message &&
          retry->terminal_error->operation() == "prepare");
    const auto again = runtime->finish_stop();
    check_error(again, ErrorCode::unavailable);
    check(again.error().message() == message && stops == 1);
}
