#include <universal/error.hpp>

#include <new>
#include <stdexcept>
#include <utility>

namespace universal {
namespace {

bool try_set_diagnostic(std::optional<std::string>& field, std::string_view text) {
    if (text.empty() || field.has_value()) {
        return false;
    }

    try {
        field.emplace(text);
        return true;
    } catch (const std::bad_alloc&) {
        return false;
    } catch (const std::length_error&) {
        return false;
    }
}

} // namespace

std::string_view error_code_name(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::invalid_argument:
        return "invalid_argument";
    case ErrorCode::unsupported:
        return "unsupported";
    case ErrorCode::unavailable:
        return "unavailable";
    case ErrorCode::permission_denied:
        return "permission_denied";
    case ErrorCode::timeout:
        return "timeout";
    case ErrorCode::cancelled:
        return "cancelled";
    case ErrorCode::resource_exhausted:
        return "resource_exhausted";
    case ErrorCode::internal_error:
        return "internal_error";
    case ErrorCode::unclassified:
        return "unclassified";
    case ErrorCode::invalid_state:
        return "invalid_state";
    case ErrorCode::not_found:
        return "not_found";
    case ErrorCode::ambiguous:
        return "ambiguous";
    }
    return {};
}

Error::Error(ErrorCode code, std::optional<NativeError> native) noexcept
    : code_(code), native_(native) {}

Error& Error::operator=(const Error& other) {
    if (this != &other) {
        Error copy{other};
        *this = std::move(copy);
    }
    return *this;
}

ErrorCode Error::code() const noexcept {
    return code_;
}

std::optional<NativeError> Error::native_error() const noexcept {
    return native_;
}

std::string_view Error::message() const & noexcept {
    return message_ ? std::string_view{*message_} : std::string_view{};
}

std::string_view Error::operation() const & noexcept {
    return operation_ ? std::string_view{*operation_} : std::string_view{};
}

bool Error::try_set_message(std::string_view text) {
    return try_set_diagnostic(message_, text);
}

bool Error::try_set_operation(std::string_view name) {
    return try_set_diagnostic(operation_, name);
}

} // namespace universal
