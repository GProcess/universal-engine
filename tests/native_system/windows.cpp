#include "windows_inputs.hpp"

#include "check.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

namespace {

using namespace universal;
using namespace universal::native_system;
using namespace native_test;
using namespace std::chrono;

constexpr auto win32 = NativeErrorDomain::win32;
constexpr auto unavailable = ErrorCode::unavailable;
constexpr auto denied = ErrorCode::permission_denied;
constexpr auto exhausted = ErrorCode::resource_exhausted;
constexpr auto unsupported = ErrorCode::unsupported;
constexpr DWORD unknown_failure = 0xF1234567;

struct TestCore {
    LOGICAL_PROCESSOR_RELATIONSHIP relationship = RelationProcessorCore;
    DWORD size = sizeof(TestCore);
    PROCESSOR_RELATIONSHIP processor{};
};
static_assert(offsetof(TestCore, processor) ==
              offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, Processor));

TestCore core(WORD group, KAFFINITY mask) {
    TestCore record;
    record.processor.GroupCount = 1;
    record.processor.GroupMask[0].Group = group;
    record.processor.GroupMask[0].Mask = mask;
    return record;
}

constexpr DWORD buffer_size = 3 * sizeof(TestCore);

struct TopologyScript {
    std::array<TestCore, 3> records{core(0, 0x5), core(0, 0x2), core(1, 0x5)};
    DWORD capacity = buffer_size;
    DWORD written = buffer_size;
    DWORD sizing_error = ERROR_INSUFFICIENT_BUFFER;
    DWORD fill_error = ERROR_SUCCESS;
    int calls = 0;
};

TopologyScript topology;

BOOL WINAPI query_topology(LOGICAL_PROCESSOR_RELATIONSHIP relationship,
                           PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX buffer, PDWORD size) {
    check(relationship == RelationProcessorCore);
    ++topology.calls;
    if (!buffer) {
        check(*size == 0);
        *size = topology.capacity;
        if (topology.sizing_error == ERROR_SUCCESS) {
            return TRUE;
        }
        SetLastError(topology.sizing_error);
        return FALSE;
    }
    check(*size == topology.capacity);
    if (topology.fill_error != ERROR_SUCCESS) {
        *size += sizeof(TestCore);
        SetLastError(topology.fill_error);
        return FALSE;
    }
    std::memcpy(buffer, topology.records.data(), std::min({buffer_size, *size, topology.written}));
    *size = topology.written;
    SetLastError(unknown_failure);
    return TRUE;
}

struct HostnameScript {
    std::wstring name = L"local-\u00C9-\U0001F30D.example";
    DWORD capacity = static_cast<DWORD>(name.size() + 1);
    DWORD sizing_error = ERROR_MORE_DATA;
    DWORD fill_error = ERROR_SUCCESS;
    bool terminate = true;
    bool report_capacity = false;
    int calls = 0;
};

HostnameScript hostname;

BOOL WINAPI query_hostname(COMPUTER_NAME_FORMAT format, LPWSTR buffer, LPDWORD size) {
    check(format == ComputerNameDnsHostname);
    ++hostname.calls;
    if (!buffer) {
        check(*size == 0);
        *size = hostname.capacity;
        if (hostname.sizing_error == ERROR_SUCCESS) {
            return TRUE;
        }
        SetLastError(hostname.sizing_error);
        return FALSE;
    }
    check(*size == hostname.capacity);
    if (hostname.fill_error != ERROR_SUCCESS) {
        ++*size;
        SetLastError(hostname.fill_error);
        return FALSE;
    }
    check(hostname.name.size() < *size);
    std::ranges::copy(hostname.name, buffer);
    if (hostname.terminate) {
        buffer[hostname.name.size()] = L'\0';
    }
    if (!hostname.report_capacity) {
        *size = static_cast<DWORD>(hostname.name.size());
    }
    SetLastError(unknown_failure);
    return TRUE;
}

void test_windows_identity_and_time() {
    const auto os = windows_os(IMAGE_FILE_MACHINE_AMD64);
    check(os && os->family == "windows" && os->name == "Windows" && !os->version &&
          os->native_architecture == "x86-64");
    const auto arm = windows_os(IMAGE_FILE_MACHINE_ARM64);
    check(arm && arm->native_architecture == "aarch64");
    check_error(windows_os(IMAGE_FILE_MACHINE_UNKNOWN), unavailable);
    check(windows_uptime(0) == 0ms);
    check(windows_uptime(9'999) == 0ms);
    check(windows_uptime(10'000) == 1ms);
    check(windows_uptime(std::numeric_limits<ULONGLONG>::max()) == 1'844'674'407'370'955ms);
}

void test_hostname() {
    check(windows_hostname(query_hostname) == "local-\xC3\x89-\xF0\x9F\x8C\x8D.example");
    check(hostname.calls == 2);
    check_error(utf16_to_text(L""), unavailable);
    check_error(utf16_to_text({L"n\0n", 3}), unavailable);
    check_error(utf16_to_text(L"\x001F"), unavailable);
    check_error(utf16_to_text(L"\x007F"), unavailable);
    check_error(utf16_to_text(L"\x0080"), unavailable);
    check_native(utf16_to_text(L"\xD800"), unavailable, win32, ERROR_NO_UNICODE_TRANSLATION);
    check_native(utf16_to_text(L"\xDC00"), unavailable, win32, ERROR_NO_UNICODE_TRANSLATION);

    hostname = {};
    hostname.capacity = hostname_capacity;
    hostname.name.assign(hostname_capacity - 1, L'x');
    const auto exact = windows_hostname(query_hostname);
    check(exact && exact->size() == hostname_capacity - 1);
    hostname.capacity = hostname_capacity + 1;
    hostname.calls = 0;
    const auto over = windows_hostname(query_hostname);
    check_error(over, unavailable);
    check(!over.error().native_error() && hostname.calls == 1);

    hostname = {};
    hostname.capacity = 1;
    check_error(windows_hostname(query_hostname), unavailable);
    hostname = {};
    hostname.sizing_error = ERROR_SUCCESS;
    check_error(windows_hostname(query_hostname), unavailable);
    hostname.sizing_error = ERROR_INSUFFICIENT_BUFFER;
    check_native(windows_hostname(query_hostname), unavailable, win32, ERROR_INSUFFICIENT_BUFFER);
    hostname.sizing_error = ERROR_ACCESS_DENIED;
    check_native(windows_hostname(query_hostname), denied, win32, ERROR_ACCESS_DENIED);

    hostname = {};
    hostname.fill_error = ERROR_MORE_DATA;
    check_native(windows_hostname(query_hostname), unavailable, win32, ERROR_MORE_DATA);
    check(hostname.calls == 2);
    hostname.fill_error = unknown_failure;
    check_native(windows_hostname(query_hostname), unavailable, win32, unknown_failure);
    hostname.fill_error = ERROR_SUCCESS;
    hostname.terminate = false;
    const auto missing_terminator = windows_hostname(query_hostname);
    check_error(missing_terminator, unavailable);
    check(!missing_terminator.error().native_error());
    hostname.terminate = true;
    hostname.report_capacity = true;
    check_error(windows_hostname(query_hostname), unavailable);
    hostname.report_capacity = false;
    hostname.name.clear();
    check_error(windows_hostname(query_hostname), unavailable);
}

void test_topology() {
    auto physical = windows_topology(query_topology, 5);
    check(physical && *physical == 3u && topology.calls == 2);
    physical = windows_topology(std::unexpected(win32_error(ERROR_PROC_NOT_FOUND)), 5);
    check(physical && !*physical);
    check_native(windows_topology(std::unexpected(win32_error(ERROR_ACCESS_DENIED)), 5), denied,
                 win32, ERROR_ACCESS_DENIED);

    topology = {};
    topology.sizing_error = ERROR_MORE_DATA;
    check_native(windows_topology(query_topology, 5), unavailable, win32, ERROR_MORE_DATA);
    topology.sizing_error = ERROR_SUCCESS;
    check_error(windows_topology(query_topology, 5), unavailable);
    topology.sizing_error = ERROR_NOT_SUPPORTED;
    check_native(windows_topology(query_topology, 5), unsupported, win32, ERROR_NOT_SUPPORTED);

    topology = {};
    topology.capacity = static_cast<DWORD>(topology_limit);
    physical = windows_topology(query_topology, 5);
    check(physical && *physical == 3u);
    ++topology.capacity;
    topology.calls = 0;
    const auto excess = windows_topology(query_topology, 5);
    check_error(excess, unavailable);
    check(!excess.error().native_error() && topology.calls == 1);
    topology.capacity = 0;
    check_error(windows_topology(query_topology, 5), unavailable);

    topology = {};
    topology.fill_error = ERROR_INSUFFICIENT_BUFFER;
    check_native(windows_topology(query_topology, 5), unavailable, win32,
                 ERROR_INSUFFICIENT_BUFFER);
    check(topology.calls == 2);
    topology.fill_error = ERROR_OUTOFMEMORY;
    check_native(windows_topology(query_topology, 5), exhausted, win32, ERROR_OUTOFMEMORY);
    topology.fill_error = ERROR_SUCCESS;
    topology.written = buffer_size + 1;
    check_error(windows_topology(query_topology, 5), unavailable);
    topology.written = buffer_size - 1;
    check_error(windows_topology(query_topology, 5), unavailable);
    topology.written = buffer_size - sizeof(TestCore);
    check_error(windows_topology(query_topology, 5), unavailable);

    std::array records{core(0, 0x1), core(1, 0x1)};
    const auto bytes = std::as_bytes(std::span{records});
    check(count_cores(bytes, 2) == 2u);
    check_error(count_cores(bytes.subspan(1), 2), unavailable);
    records[0].size = 0;
    check_error(count_cores(bytes, 2), unavailable);
    records[0].size = sizeof(TestCore) - 1;
    check_error(count_cores(bytes, 2), unavailable);
    records[0].size = sizeof(TestCore) + 8;
    check_error(count_cores(bytes, 2), unavailable);
    records[0] = core(0, 0x1);
    records[0].relationship = RelationProcessorPackage;
    check_error(count_cores(bytes, 2), unavailable);
    records[0] = core(0, 0x1);
    records[0].processor.GroupCount = 0;
    check_error(count_cores(bytes, 2), unavailable);
    records[0].processor.GroupCount = 2;
    check_error(count_cores(bytes, 2), unavailable);
    records[0] = core(0, 0);
    check_error(count_cores(bytes, 2), unavailable);
    records[0] = core(ALL_PROCESSOR_GROUPS, 0x1);
    check_error(count_cores(bytes, 2), unavailable);
    records[0] = core(1, 0x1);
    check_error(count_cores(bytes, 2), unavailable);
}

void test_context() {
    const auto missing = kernel_entry("UniversalSyntheticMissingEntryPoint");
    check_native(missing, unsupported, win32, ERROR_PROC_NOT_FOUND);

    hostname = {};
    hostname.fill_error = unknown_failure;
    auto result = read_section(
        "system.hostname.read", [] { return windows_hostname(query_hostname); }, validate_hostname);
    check_native(result, unavailable, win32, unknown_failure);
    check(result.error().operation() == "system.hostname.read");

    auto original = win32_error(ERROR_ACCESS_DENIED);
    check(original.try_set_operation("system.os.read"));
    check(original.try_set_message("Synthetic cause"));
    auto preserved = read_section(
        "system.cpu.read",
        [&]() -> Result<CpuInfo> { return std::unexpected(std::move(original)); }, validate_cpu);
    check_native(preserved, denied, win32, ERROR_ACCESS_DENIED);
    check(preserved.error().operation() == "system.os.read" &&
          preserved.error().message() == "Synthetic cause");

    auto allocation = read_section(
        "system.hostname.read", []() -> Result<std::string> { throw std::bad_alloc{}; },
        validate_hostname);
    check_error(allocation, exhausted);
    check(allocation.error().operation() == "system.hostname.read" &&
          !allocation.error().native_error());
}

} // namespace

int main() {
    std::cout << "Windows x64 synthetic inputs and simulated API responses\n";
    test_windows_identity_and_time();
    test_hostname();
    test_topology();
    test_context();
}
