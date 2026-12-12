#include <universal/error.hpp>

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

struct AllocationProbe {
    std::size_t calls = 0;
    std::size_t fail_at_size = 0;
    std::size_t failed_size = 0;
};

constinit thread_local AllocationProbe* active_probe = nullptr;

class ScopedProbe {
public:
    explicit ScopedProbe(AllocationProbe& probe) noexcept {
        active_probe = &probe;
    }

    ~ScopedProbe() {
        active_probe = nullptr;
    }

    ScopedProbe(const ScopedProbe&) = delete;
    ScopedProbe& operator=(const ScopedProbe&) = delete;
};

} // namespace

// Only this executable replaces ordinary scalar allocation. Both ordinary delete forms
// pair with malloc, including the sized deallocation selected by some compilers.
void* operator new(std::size_t size) {
    if (active_probe != nullptr) {
        ++active_probe->calls;
        if (active_probe->fail_at_size != 0 && size >= active_probe->fail_at_size &&
            active_probe->failed_size == 0) {
            active_probe->failed_size = size;
            throw std::bad_alloc{};
        }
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

namespace {

using universal::Error;
using universal::ErrorCode;
using universal::NativeError;
using universal::NativeErrorDomain;

constexpr NativeError synthetic_native{NativeErrorDomain::win32, 0x80000001u};
constexpr std::size_t diagnostic_size = 2048;

bool matches_native(const Error& error, std::optional<NativeError> expected) {
    const auto actual = error.native_error();
    if (!expected) {
        return !actual;
    }
    return actual && actual->domain == expected->domain && actual->value == expected->value;
}

bool check_positive_control() {
    const std::string text(diagnostic_size, 'x');
    Error error{ErrorCode::unavailable};
    AllocationProbe probe;
    bool attached = false;
    {
        ScopedProbe armed{probe};
        attached = error.try_set_message(text);
    }
    std::cout << "Positive control observed " << probe.calls << " allocation(s)\n";
    if (!attached || error.message() != text || probe.calls == 0) {
        std::cerr << "Allocation probe failed its positive control\n";
        return false;
    }
    return true;
}

bool check_minimal(std::optional<NativeError> native) {
    const auto target_native = native ? std::nullopt : std::optional{synthetic_native};
    AllocationProbe probe;
    bool preserved = false;
    {
        ScopedProbe armed{probe};
        Error source{ErrorCode::unavailable, native};
        Error moved{std::move(source)};
        const bool move_preserved = moved.code() == ErrorCode::unavailable &&
                                    matches_native(moved, native) && moved.message().empty() &&
                                    moved.operation().empty();
        Error assigned{ErrorCode::timeout, target_native};
        assigned = std::move(moved);
        preserved = move_preserved && assigned.code() == ErrorCode::unavailable &&
                    matches_native(assigned, native) && assigned.message().empty() &&
                    assigned.operation().empty();
    }
    const auto detail = native ? "with native detail" : "without native detail";
    std::cout << "Minimal construction, move construction and move assignment " << detail << ": "
              << probe.calls << " allocation(s)\n";
    if (!preserved || probe.calls != 0) {
        std::cerr << "Minimal error " << detail << " lost data or allocated\n";
        return false;
    }
    return true;
}

struct DiagnosticField {
    std::string_view name;
    bool (Error::*set)(std::string_view);
    std::string_view (Error::*get)() const & noexcept;
};

bool check_failed_attachment(DiagnosticField field, DiagnosticField other) {
    constexpr std::string_view previous = "Existing diagnostic";
    const std::string text(diagnostic_size, 'x');
    Error error{ErrorCode::permission_denied, synthetic_native};
    if (!(error.*other.set)(previous)) {
        std::cerr << "Could not prepare existing diagnostic for " << field.name << " test\n";
        return false;
    }

    // Target the text storage allocation even when the Debug STL allocates a small proxy first.
    AllocationProbe probe{.fail_at_size = text.size()};
    bool attached = false;
    {
        ScopedProbe armed{probe};
        attached = (error.*field.set)(text);
    }
    std::cout << field.name << " attachment observed " << probe.calls
              << " allocation request(s), injected failure at " << probe.failed_size << " bytes\n";
    if (probe.failed_size == 0 || attached || !(error.*field.get)().empty() ||
        (error.*other.get)() != previous || error.code() != ErrorCode::permission_denied ||
        !matches_native(error, synthetic_native)) {
        std::cerr << field.name << " attachment did not fail cleanly with prior data intact\n";
        return false;
    }

    if (!(error.*field.set)(text) || (error.*field.get)() != text ||
        (error.*other.get)() != previous) {
        std::cerr << field.name << " attachment could not be retried after disarming the probe\n";
        return false;
    }
    std::cout << field.name << " attachment preserved existing data and succeeded on retry\n";
    return true;
}

bool check_failed_copy_assignment() {
    constexpr std::string_view previous_operation = "wait_for_source";
    constexpr std::string_view source_operation = "open_required_source";
    const std::string source_message(diagnostic_size, 'x');
    Error destination{ErrorCode::timeout};
    Error source{ErrorCode::permission_denied, synthetic_native};
    if (!destination.try_set_operation(previous_operation) ||
        !source.try_set_message(source_message) || !source.try_set_operation(source_operation)) {
        std::cerr << "Could not prepare errors for the copy-assignment test\n";
        return false;
    }

    const auto matches_source = [&](const Error& error) {
        return error.code() == ErrorCode::permission_denied &&
               matches_native(error, synthetic_native) && error.message() == source_message &&
               error.operation() == source_operation;
    };
    AllocationProbe probe{.fail_at_size = source_message.size()};
    bool propagated = false;
    try {
        ScopedProbe armed{probe};
        destination = source;
    } catch (const std::bad_alloc&) {
        propagated = true;
    }
    std::cout << "Copy assignment observed " << probe.calls
              << " allocation request(s), injected failure at " << probe.failed_size << " bytes\n";
    if (probe.failed_size == 0 || !propagated) {
        std::cerr << "Copy assignment failed to propagate an injected std::bad_alloc\n";
        return false;
    }
    std::cout << "Copy assignment propagated std::bad_alloc\n";

    if (!matches_source(source)) {
        std::cerr << "Copy assignment changed the source after the failure\n";
        return false;
    }
    if (destination.code() != ErrorCode::timeout || destination.native_error() ||
        !destination.message().empty() || destination.operation() != previous_operation) {
        std::cerr << "Copy assignment changed the destination after the failure (code="
                  << universal::error_code_name(destination.code())
                  << ", native detail=" << (destination.native_error() ? "present" : "absent")
                  << ", message=" << (destination.message().empty() ? "empty" : "populated")
                  << ", operation=" << destination.operation() << ")\n";
        return false;
    }

    destination = source;
    if (!matches_source(destination) || !matches_source(source)) {
        std::cerr << "Copy assignment retry did not preserve all source fields in both errors\n";
        return false;
    }
    const Error& alias = destination;
    destination = alias;
    if (!matches_source(destination)) {
        std::cerr << "Copy self-assignment through an alias changed the destination\n";
        return false;
    }
    std::cout << "Copy assignment preserved both errors on failure and passed retry and "
                 "self-assignment\n";
    return true;
}

} // namespace

int main() {
    constexpr DiagnosticField message{"message", &Error::try_set_message, &Error::message};
    constexpr DiagnosticField operation{"operation", &Error::try_set_operation, &Error::operation};
    std::cout << "Allocation coverage: current-thread calls to ordinary scalar operator new. "
                 "Allocations that bypass it are outside probe coverage.\n";

    const bool positive_ok = check_positive_control();
    const bool minimal_ok = check_minimal(std::nullopt);
    const bool native_ok = check_minimal(synthetic_native);
    const bool message_ok = check_failed_attachment(message, operation);
    const bool operation_ok = check_failed_attachment(operation, message);
    const bool copy_assignment_ok = check_failed_copy_assignment();
    const bool all_passed =
        positive_ok && minimal_ok && native_ok && message_ok && operation_ok && copy_assignment_ok;
    return all_passed ? 0 : 1;
}
