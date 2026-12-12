#pragma once

#include "common.hpp"

#include <span>

#include <windows.h>

namespace universal::native_system {

// Hostname storage is bounded in UTF-16 code units, including the terminating NUL.
inline constexpr DWORD hostname_capacity = 1'024;

using TopologyQuery = BOOL(WINAPI*)(LOGICAL_PROCESSOR_RELATIONSHIP,
                                    PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, PDWORD);
using HostnameQuery = decltype(&GetComputerNameExW);

[[nodiscard]] Error win32_error(DWORD code);
[[nodiscard]] Result<FARPROC> kernel_entry(const char* name);
[[nodiscard]] Result<OsInfo> windows_os(USHORT native_machine);
[[nodiscard]] Result<std::uint32_t> count_cores(std::span<const std::byte> bytes, DWORD logical);
[[nodiscard]] Result<std::optional<std::uint32_t>> windows_topology(Result<TopologyQuery> query,
                                                                    DWORD logical);
[[nodiscard]] Result<std::string> windows_hostname(HostnameQuery query);
[[nodiscard]] Result<std::string> utf16_to_text(std::wstring_view text);
[[nodiscard]] std::chrono::milliseconds windows_uptime(ULONGLONG ticks);

} // namespace universal::native_system
