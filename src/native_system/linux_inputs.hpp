#pragma once

#include "common.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <span>

namespace universal::native_system {

inline constexpr std::size_t system_file_limit = 65'536;
inline constexpr std::size_t cpu_list_limit = 4'096;
inline constexpr std::uint32_t topology_cpu_limit = 4'096;

using File = Result<std::optional<std::string>>;
using FileReader = std::function<File(const char*, std::size_t, std::size_t&)>;

[[nodiscard]] Error posix_error(int code);
[[nodiscard]] Result<OsInfo> linux_os(std::string_view machine, const FileReader& read_file);
[[nodiscard]] Result<MemoryInfo> parse_meminfo(std::string_view text);
[[nodiscard]] Result<CpuInfo> linux_cpu(long logical, int error, const FileReader& read_file);
[[nodiscard]] Result<std::chrono::milliseconds> linux_uptime(std::int64_t seconds,
                                                             std::int64_t nanoseconds);

template <std::size_t N> Result<std::string_view> uname_text(const char (&field)[N]) {
    const auto end = std::find(field, field + N, '\0');
    const std::string_view text{field, end};
    if (end == field + N || !valid_text(text)) {
        return fail();
    }
    return text;
}

// Each read fills at most the allowed remainder. A one-byte probe distinguishes exact limits
// from a prefix, including when a pseudo-file reports a zero size.
template <typename Read>
Result<std::string> read_bounded(Read read, std::size_t limit, std::size_t& remaining) {
    std::array<char, 4096> buffer;
    std::string value;
    for (;;) {
        const auto request = std::min({buffer.size(), limit - value.size(), remaining});
        auto count = read(std::span{buffer.data(), request == 0 ? 1 : request});
        if (!count) {
            return std::unexpected(std::move(count).error());
        }
        remaining -= std::min(*count, remaining);
        if (*count == 0) {
            return value;
        }
        if (*count > request) {
            return fail();
        }
        value.append(buffer.data(), *count);
    }
}

} // namespace universal::native_system
