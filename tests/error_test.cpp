#include <universal/result.hpp>

#include <array>
#include <cstdint>
#include <expected>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace {

using universal::Error;
using universal::ErrorCode;
using universal::NativeError;
using universal::NativeErrorDomain;
using universal::Result;

static_assert(std::is_same_v<Result<int>, std::expected<int, Error>>);
static_assert(std::is_same_v<Result<void>, std::expected<void, Error>>);
static_assert(!std::is_default_constructible_v<Error>);
static_assert(!std::is_convertible_v<ErrorCode, Error>);
static_assert(std::is_nothrow_constructible_v<Error, ErrorCode>);
static_assert(std::is_nothrow_constructible_v<Error, ErrorCode, std::optional<NativeError>>);
static_assert(std::is_copy_constructible_v<Error> && std::is_copy_assignable_v<Error>);
static_assert(std::is_nothrow_move_constructible_v<Error>);
static_assert(std::is_nothrow_move_assignable_v<Error>);
static_assert(std::is_move_constructible_v<Result<std::unique_ptr<int>>>);
static_assert(!std::is_copy_constructible_v<Result<std::unique_ptr<int>>>);

template <typename T>
concept HasMessage = requires(T&& error) { std::forward<T>(error).message(); };

template <typename T>
concept HasOperation = requires(T&& error) { std::forward<T>(error).operation(); };

static_assert(HasMessage<Error&> && HasMessage<const Error&>);
static_assert(HasOperation<Error&> && HasOperation<const Error&>);
static_assert(!HasMessage<Error> && !HasMessage<const Error>);
static_assert(!HasOperation<Error> && !HasOperation<const Error>);

bool check(bool condition, std::string_view failure) {
    if (!condition) {
        std::cerr << failure << '\n';
    }
    return condition;
}

bool check_names() {
    constexpr std::array names = {
        std::pair{ErrorCode::invalid_argument, "invalid_argument"},
        std::pair{ErrorCode::unsupported, "unsupported"},
        std::pair{ErrorCode::unavailable, "unavailable"},
        std::pair{ErrorCode::permission_denied, "permission_denied"},
        std::pair{ErrorCode::timeout, "timeout"},
        std::pair{ErrorCode::cancelled, "cancelled"},
        std::pair{ErrorCode::resource_exhausted, "resource_exhausted"},
        std::pair{ErrorCode::internal_error, "internal_error"},
        std::pair{ErrorCode::unclassified, "unclassified"},
        std::pair{ErrorCode::invalid_state, "invalid_state"},
        std::pair{ErrorCode::not_found, "not_found"},
        std::pair{ErrorCode::ambiguous, "ambiguous"},
    };
    static_assert(names.size() == 12);
    for (const auto& [code, name] : names) {
        if (universal::error_code_name(code) != name) {
            std::cerr << "Expected code name " << name << '\n';
            return false;
        }
    }
    return check(universal::error_code_name(static_cast<ErrorCode>(-1)).empty() &&
                     universal::error_code_name(static_cast<ErrorCode>(999)).empty(),
                 "An unknown error code had a name");
}

constexpr std::uint32_t synthetic_native_value = 0x80000001u;

bool has_native(const Error& error, NativeErrorDomain domain) {
    const auto native = error.native_error();
    return native && native->domain == domain && native->value == synthetic_native_value;
}

bool check_native_errors() {
    const Error minimal{ErrorCode::unsupported};
    const Error win32{ErrorCode::permission_denied,
                      NativeError{NativeErrorDomain::win32, synthetic_native_value}};
    const Error posix{ErrorCode::unavailable,
                      NativeError{NativeErrorDomain::posix_errno, synthetic_native_value}};
    Error copy = win32;
    Error moved = std::move(copy);
    return check(minimal.code() == ErrorCode::unsupported && !minimal.native_error() &&
                     minimal.message().empty() && minimal.operation().empty(),
                 "Minimal error without native detail was incorrect") &&
           check(win32.code() == ErrorCode::permission_denied &&
                     has_native(win32, NativeErrorDomain::win32) && win32.message().empty() &&
                     win32.operation().empty(),
                 "Minimal error with synthetic Win32 detail was incorrect") &&
           check(posix.code() == ErrorCode::unavailable &&
                     has_native(posix, NativeErrorDomain::posix_errno),
                 "Same synthetic value lost its distinct POSIX domain or classification") &&
           check(moved.code() == ErrorCode::permission_denied &&
                     has_native(moved, NativeErrorDomain::win32),
                 "Copy and move lost the original classification or native detail");
}

bool check_diagnostics() {
    constexpr std::string_view message = "A required source is unavailable";
    constexpr std::string_view operation = "read_required_source";
    Error error{ErrorCode::unavailable};
    if (!check(!error.try_set_message({}) && !error.try_set_operation({}) &&
                   error.message().empty() && error.operation().empty(),
               "An empty diagnostic changed a field") ||
        !check(error.try_set_message(std::string{message}) && error.message() == message,
               "The message did not survive destruction of its input")) {
        return false;
    }

    std::string operation_buffer{operation};
    if (!check(error.try_set_operation(operation_buffer), "Could not store the first operation")) {
        return false;
    }
    operation_buffer.front() = 'X';
    if (!check(!error.try_set_message("Replacement message") &&
                   !error.try_set_operation("outer_operation") && error.message() == message &&
                   error.operation() == operation && error.code() == ErrorCode::unavailable &&
                   !error.native_error(),
               "A modified input or duplicate attachment changed existing data")) {
        return false;
    }

    Error copy = error;
    Error assigned{ErrorCode::timeout};
    assigned = error;
    if (!check(copy.message().data() != error.message().data() &&
                   copy.operation().data() != error.operation().data() &&
                   assigned.message().data() != error.message().data() &&
                   assigned.operation().data() != error.operation().data(),
               "A copy borrowed text from its source")) {
        return false;
    }

    Error moved = std::move(copy);
    error = std::move(assigned);
    return check(moved.code() == ErrorCode::unavailable && moved.message() == message &&
                     moved.operation() == operation && error.code() == ErrorCode::unavailable &&
                     error.message() == message && error.operation() == operation,
                 "Copy or move failed to preserve owned diagnostic text");
}

bool check_results() {
    const Result<int> value = 42;
    const Result<void> done;
    Result<std::unique_ptr<int>> pointer = std::make_unique<int>(17);
    const auto moved_pointer = std::move(pointer);
    const Result<std::optional<int>> absent{std::in_place};
    if (!check(value && *value == 42 && done && moved_pointer && *moved_pointer &&
                   **moved_pointer == 17 && absent && !absent->has_value(),
               "A Result lost its scalar, void, move-only, or absent-optional success")) {
        return false;
    }

    Error error{ErrorCode::timeout,
                NativeError{NativeErrorDomain::win32, synthetic_native_value}};
    if (!check(error.try_set_message("Deadline expired") && error.try_set_operation("read"),
               "Could not prepare an error for Result propagation")) {
        return false;
    }

    const Result<int> failed_value = std::unexpected{std::move(error)};
    if (!check(!failed_value, "Scalar Result incorrectly reported success")) {
        return false;
    }
    Result<void> failed_void = std::unexpected{failed_value.error()};
    const Result<std::unique_ptr<int>> failed_pointer = std::unexpected{failed_value.error()};
    const Result<std::optional<int>> failed_optional =
        std::unexpected{std::move(failed_void).error()};
    if (!check(!failed_void && !failed_pointer && !failed_optional,
               "A propagated failure became a success")) {
        return false;
    }
    return check(failed_optional.error().code() == ErrorCode::timeout &&
                     has_native(failed_optional.error(), NativeErrorDomain::win32) &&
                     failed_optional.error().message() == "Deadline expired" &&
                     failed_optional.error().operation() == "read",
                 "Result propagation lost classification, native detail, or context");
}

} // namespace

int main() {
    std::cout << UNIVERSAL_TEST_PLATFORM << ' ' << UNIVERSAL_TEST_CONFIGURATION
              << " sizes in bytes: Error=" << sizeof(Error) << ", Result<void>="
              << sizeof(Result<void>) << ", Result<int>=" << sizeof(Result<int>)
              << ", Result<std::unique_ptr<int>>=" << sizeof(Result<std::unique_ptr<int>>) << '\n';

    const bool names_ok = check_names();
    const bool native_ok = check_native_errors();
    const bool diagnostics_ok = check_diagnostics();
    const bool results_ok = check_results();
    return names_ok && native_ok && diagnostics_ok && results_ok ? 0 : 1;
}
