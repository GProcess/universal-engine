#pragma once

#include <universal/error.hpp>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <source_location>
#include <string_view>

namespace native_test {

inline void check(bool valid, std::source_location where = std::source_location::current()) {
    if (!valid) {
        const std::string_view path = where.file_name();
        const auto separator = path.find_last_of("/\\");
        std::cerr << path.substr(separator == path.npos ? 0 : separator + 1) << '(' << where.line()
                  << ") check failed\n";
        std::exit(EXIT_FAILURE);
    }
}

template <typename Result>
void check_error(const Result& result, universal::ErrorCode code,
                 std::source_location where = std::source_location::current()) {
    check(!result && result.error().code() == code, where);
}

template <typename Result>
void check_native(const Result& result, universal::ErrorCode code,
                  universal::NativeErrorDomain domain, std::uint32_t raw,
                  std::source_location where = std::source_location::current()) {
    check_error(result, code, where);
    const auto detail = result.error().native_error();
    check(detail && detail->domain == domain && detail->value == raw, where);
}

} // namespace native_test
