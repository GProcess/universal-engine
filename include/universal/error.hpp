#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace universal {

/// Classifies an expected failure. The underlying numeric values are private.
enum class ErrorCode {
    invalid_argument,   ///< A caller argument violates the operation contract.
    unsupported,        ///< The implementation or platform does not provide the operation.
    unavailable,        ///< A supported operation cannot currently use a required dependency.
    permission_denied,  ///< Access was denied.
    timeout,            ///< The applicable deadline was reached.
    cancelled,          ///< Cancellation of the operation was confirmed.
    resource_exhausted, ///< A required resource was exhausted.
    internal_error,     ///< A confirmed, recoverable failure occurred inside the engine.
    unclassified,       ///< A confirmed failure with no sounder classification.
    invalid_state,      ///< The operation is invalid in the current state or while another owns it.
    not_found,          ///< No declared binding matches the requested scope.
    ambiguous,          ///< Multiple declared bindings match the requested scope.
};

/// Identifies the native API family that reported a failure.
enum class NativeErrorDomain { win32, posix_errno };

/// Native diagnostic detail. The raw value retains all 32 bits in its original domain.
struct NativeError {
    /// Interpret value only with this domain and the failing operation.
    NativeErrorDomain domain;
    /// Original native bits for restricted diagnostics only.
    std::uint32_t value;
};

/// Returns the stable code name from static storage, or an empty view for an undeclared value.
[[nodiscard]] std::string_view error_code_name(ErrorCode code) noexcept;

/// Owns the classification and optional internal diagnostics for a confirmed failure.
/// Copies own independent text. Construction and movement of minimal errors allocate nothing.
/// A moved-from object's diagnostic fields are in a valid but unspecified state.
/// Synchronize access to an instance when any thread mutates it.
class Error {
public:
    /// Constructs a minimal error with a valid code and optional native detail.
    explicit Error(ErrorCode code, std::optional<NativeError> native = std::nullopt) noexcept;

    /// Copy independently. Owned diagnostics can cause allocation failure.
    Error(const Error&) = default;
    /// Transfer diagnostic ownership and invalidate prior borrows.
    Error(Error&&) = default;

    /// Replaces this error with an independent copy. If copying throws, both errors are unchanged.
    Error& operator=(const Error& other);
    /// Replace by move. Discard views into both objects.
    Error& operator=(Error&&) = default;

    /// Returns the classification supplied by the producer.
    [[nodiscard]] ErrorCode code() const noexcept;

    /// Returns the original native detail, if supplied by the producer.
    [[nodiscard]] std::optional<NativeError> native_error() const noexcept;

    /// Borrows the message, or returns an empty view if absent. Mutation, movement, assignment,
    /// or destruction of this error can invalidate the view.
    [[nodiscard]] std::string_view message() const & noexcept;

    /// Borrows the operation name, or returns an empty view if absent. Mutation, movement,
    /// assignment, or destruction of this error can invalidate the view.
    [[nodiscard]] std::string_view operation() const & noexcept;

    std::string_view message() const && = delete;
    std::string_view operation() const && = delete;

    /// Copies an approved, engine-authored UTF-8 message into an absent field.
    /// Producers must validate and bound any external values before copying.
    /// Returns false on empty input, an occupied field, or allocation or length failure.
    /// A failed attachment leaves the error unchanged.
    [[nodiscard]] bool try_set_message(std::string_view text);

    /// Copies one approved internal UTF-8 operation name, closest to the failure.
    /// Producers must validate and bound any external values before copying.
    /// Returns false on empty input, an occupied field, or allocation or length failure.
    /// A failed attachment leaves the error unchanged.
    [[nodiscard]] bool try_set_operation(std::string_view name);

private:
    ErrorCode code_;
    std::optional<NativeError> native_;
    std::optional<std::string> message_;
    std::optional<std::string> operation_;
};

} // namespace universal
