#include "windows_inputs.hpp"

#include <bit>
#include <cstring>
#include <limits>
#include <map>
#include <vector>

namespace universal::native_system {
namespace {

using MachineQuery = BOOL(WINAPI*)(HANDLE, USHORT*, USHORT*);
using ProcessorCountQuery = DWORD(WINAPI*)(WORD);
using InterruptTimeQuery = VOID(WINAPI*)(PULONGLONG);

Result<FARPROC> system_entry(const wchar_t* module, const char* name) {
    const auto handle = GetModuleHandleW(module);
    if (!handle) {
        const DWORD error = GetLastError();
        return std::unexpected(win32_error(error));
    }
    const auto address = GetProcAddress(handle, name);
    if (!address) {
        const DWORD error = GetLastError();
        return std::unexpected(win32_error(error));
    }
    return address;
}

bool has_win32_cause(const Error& error, DWORD code) {
    const auto native = error.native_error();
    return native && native->domain == NativeErrorDomain::win32 && native->value == code;
}

Result<FARPROC> interrupt_time_entry() {
    auto address = kernel_entry("QueryInterruptTime");
    if (!address && has_win32_cause(address.error(), ERROR_PROC_NOT_FOUND)) {
        // Some Windows builds expose this entry only in the already-loaded KernelBase.
        auto base = system_entry(L"kernelbase.dll", "QueryInterruptTime");
        if (base || !has_win32_cause(base.error(), ERROR_MOD_NOT_FOUND)) {
            return base;
        }
    }
    return address;
}

template <typename Function> Result<Function> resolve(Result<FARPROC> address) {
    if (!address) {
        return std::unexpected(std::move(address).error());
    }
    // GetProcAddress supplies the address of the named Win32 entry point. Copy its address
    // to the matching signature and calling convention without calling through FARPROC.
    return std::bit_cast<Function>(*address);
}

using ProcessorRecord = SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX;
constexpr auto processor_offset = offsetof(ProcessorRecord, Processor);
constexpr auto mask_offset = processor_offset + offsetof(PROCESSOR_RELATIONSHIP, GroupMask);
constexpr auto core_record_size = mask_offset + sizeof(GROUP_AFFINITY);
constexpr auto record_alignment = alignof(ProcessorRecord);

template <typename T> T record_field(std::span<const std::byte> bytes, std::size_t offset) {
    T value;
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

class WindowsProvider final : public SystemProvider {
  public:
    Result<OsInfo> read_os() override {
        return read_section(
            "system.os.read",
            []() -> Result<OsInfo> {
                auto query = resolve<MachineQuery>(kernel_entry("IsWow64Process2"));
                if (!query) {
                    return std::unexpected(std::move(query).error());
                }
                USHORT process_machine = 0;
                USHORT native_machine = 0;
                if (!(*query)(GetCurrentProcess(), &process_machine, &native_machine)) {
                    const DWORD error = GetLastError();
                    return std::unexpected(win32_error(error));
                }
                return windows_os(native_machine);
            },
            validate_os);
    }

    Result<CpuInfo> read_cpu() override {
        return read_section(
            "system.cpu.read",
            []() -> Result<CpuInfo> {
                auto query = resolve<ProcessorCountQuery>(kernel_entry("GetActiveProcessorCount"));
                if (!query) {
                    return std::unexpected(std::move(query).error());
                }
                const DWORD logical = (*query)(ALL_PROCESSOR_GROUPS);
                if (logical == 0) {
                    const DWORD error = GetLastError();
                    return std::unexpected(win32_error(error));
                }
                auto cores = windows_topology(
                    resolve<TopologyQuery>(kernel_entry("GetLogicalProcessorInformationEx")),
                    logical);
                if (!cores) {
                    return std::unexpected(std::move(cores).error());
                }
                return CpuInfo{logical, std::nullopt, *cores};
            },
            validate_cpu);
    }

    Result<MemoryInfo> read_memory() override {
        return read_section(
            "system.memory.read",
            []() -> Result<MemoryInfo> {
                MEMORYSTATUSEX status{};
                status.dwLength = sizeof(status);
                if (!GlobalMemoryStatusEx(&status)) {
                    const DWORD error = GetLastError();
                    return std::unexpected(win32_error(error));
                }
                return MemoryInfo{status.ullTotalPhys, status.ullAvailPhys,
                                  MemoryAvailabilityMethod::immediately_reusable};
            },
            validate_memory);
    }

    Result<std::chrono::milliseconds> read_uptime() override {
        return read_section(
            "system.uptime.read",
            []() -> Result<std::chrono::milliseconds> {
                auto query = resolve<InterruptTimeQuery>(interrupt_time_entry());
                if (!query) {
                    return std::unexpected(std::move(query).error());
                }
                ULONGLONG ticks = 0;
                (*query)(&ticks);
                return windows_uptime(ticks);
            },
            validate_uptime);
    }

    Result<std::string> read_hostname() override {
        return read_section(
            "system.hostname.read", [] { return windows_hostname(GetComputerNameExW); },
            validate_hostname);
    }
};

} // namespace

Error win32_error(DWORD code) {
    static_assert(sizeof(DWORD) == sizeof(std::uint32_t));
    auto generic = ErrorCode::unavailable;
    switch (code) {
    case ERROR_ACCESS_DENIED:
    case ERROR_PRIVILEGE_NOT_HELD:
        generic = ErrorCode::permission_denied;
        break;
    case ERROR_PROC_NOT_FOUND:
    case ERROR_CALL_NOT_IMPLEMENTED:
    case ERROR_NOT_SUPPORTED:
    case ERROR_INVALID_FLAGS:
        generic = ErrorCode::unsupported;
        break;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
    case ERROR_NO_SYSTEM_RESOURCES:
    case ERROR_NOT_ENOUGH_QUOTA:
    case ERROR_COMMITMENT_LIMIT:
        generic = ErrorCode::resource_exhausted;
        break;
    case ERROR_TIMEOUT:
        generic = ErrorCode::timeout;
        break;
    }
    return Error{generic, NativeError{NativeErrorDomain::win32, code}};
}

Result<FARPROC> kernel_entry(const char* name) {
    return system_entry(L"kernel32.dll", name);
}

Result<OsInfo> windows_os(USHORT native_machine) {
    switch (native_machine) {
    case IMAGE_FILE_MACHINE_AMD64:
        return OsInfo{"windows", "Windows", "x86-64", std::nullopt};
    case IMAGE_FILE_MACHINE_ARM64:
        return OsInfo{"windows", "Windows", "aarch64", std::nullopt};
    default:
        return fail();
    }
}

Result<std::uint32_t> count_cores(std::span<const std::byte> bytes, DWORD logical) {
    if (bytes.empty() || bytes.size() > topology_limit ||
        reinterpret_cast<std::uintptr_t>(bytes.data()) % record_alignment != 0) {
        return fail();
    }
    std::map<WORD, KAFFINITY> group_masks;
    std::uint32_t cores = 0;
    std::uint32_t threads = 0;
    while (!bytes.empty()) {
        if (bytes.size() < core_record_size) {
            return fail();
        }
        const auto size = record_field<DWORD>(bytes, offsetof(ProcessorRecord, Size));
        if (size != core_record_size || size > bytes.size() || size % record_alignment != 0 ||
            record_field<DWORD>(bytes, offsetof(ProcessorRecord, Relationship)) !=
                RelationProcessorCore ||
            record_field<WORD>(bytes, processor_offset +
                                          offsetof(PROCESSOR_RELATIONSHIP, GroupCount)) != 1) {
            return fail();
        }
        const auto mask = record_field<GROUP_AFFINITY>(bytes, mask_offset);
        if (mask.Mask == 0 || mask.Group == ALL_PROCESSOR_GROUPS) {
            return fail();
        }
        auto& seen = group_masks[mask.Group];
        if ((seen & mask.Mask) != 0) {
            return fail();
        }
        seen |= mask.Mask;
        threads += static_cast<std::uint32_t>(std::popcount(mask.Mask));
        ++cores;
        bytes = bytes.subspan(size);
    }
    if (threads != logical) {
        return fail();
    }
    return cores;
}

Result<std::optional<std::uint32_t>> windows_topology(Result<TopologyQuery> query, DWORD logical) {
    if (!query) {
        if (has_win32_cause(query.error(), ERROR_PROC_NOT_FOUND)) {
            return std::nullopt;
        }
        return std::unexpected(std::move(query).error());
    }
    DWORD size = 0;
    if ((*query)(RelationProcessorCore, nullptr, &size)) {
        return fail();
    }
    const DWORD sizing_error = GetLastError();
    if (sizing_error != ERROR_INSUFFICIENT_BUFFER) {
        return std::unexpected(win32_error(sizing_error));
    }
    if (size < core_record_size || size > topology_limit) {
        return fail();
    }
    std::vector<std::byte> buffer(size);
    if (!(*query)(RelationProcessorCore, reinterpret_cast<ProcessorRecord*>(buffer.data()),
                  &size)) {
        const DWORD error = GetLastError();
        return std::unexpected(win32_error(error));
    }
    if (size > buffer.size()) {
        return fail();
    }
    auto cores = count_cores(std::span{buffer}.first(size), logical);
    if (!cores) {
        return std::unexpected(std::move(cores).error());
    }
    return *cores;
}

Result<std::string> utf16_to_text(std::wstring_view text) {
    if (text.empty() || text.size() >= hostname_capacity) {
        return fail();
    }
    const int length = static_cast<int>(text.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length,
                                          nullptr, 0, nullptr, nullptr);
    if (bytes == 0) {
        const DWORD error = GetLastError();
        return std::unexpected(win32_error(error));
    }
    if (bytes < 0 || bytes > length * 3) {
        return fail();
    }
    std::string converted(static_cast<std::size_t>(bytes), '\0');
    const int written = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length,
                                            converted.data(), bytes, nullptr, nullptr);
    if (written == 0) {
        const DWORD error = GetLastError();
        return std::unexpected(win32_error(error));
    }
    if (written != bytes || !valid_text(converted)) {
        return fail();
    }
    return converted;
}

Result<std::string> windows_hostname(HostnameQuery query) {
    DWORD length = 0;
    if (query(ComputerNameDnsHostname, nullptr, &length)) {
        return fail();
    }
    const DWORD sizing_error = GetLastError();
    if (sizing_error != ERROR_MORE_DATA) {
        return std::unexpected(win32_error(sizing_error));
    }
    if (length < 2 || length > hostname_capacity) {
        return fail();
    }
    std::vector<wchar_t> buffer(length, L'\xFFFF');
    if (!query(ComputerNameDnsHostname, buffer.data(), &length)) {
        const DWORD error = GetLastError();
        return std::unexpected(win32_error(error));
    }
    if (length == 0 || length >= buffer.size() || buffer[length] != L'\0') {
        return fail();
    }
    return utf16_to_text({buffer.data(), length});
}

std::chrono::milliseconds windows_uptime(ULONGLONG ticks) {
    using Rep = std::chrono::milliseconds::rep;
    static_assert(std::numeric_limits<ULONGLONG>::max() / 10'000 <=
                  static_cast<ULONGLONG>(std::numeric_limits<Rep>::max()));
    return std::chrono::milliseconds{static_cast<Rep>(ticks / 10'000)};
}

} // namespace universal::native_system

namespace universal {

Result<std::unique_ptr<SystemProvider>> make_native_system_provider() {
    return native_system::make_provider<native_system::WindowsProvider>();
}

} // namespace universal
