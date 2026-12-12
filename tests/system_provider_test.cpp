#include <universal/system_provider.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <initializer_list>
#include <iostream>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace universal;
using namespace std::chrono;

static_assert(std::is_abstract_v<SystemProvider>);
static_assert(std::has_virtual_destructor_v<SystemProvider>);
static_assert(!std::is_default_constructible_v<SystemInfo>);
static_assert(!std::is_aggregate_v<SystemInfo>);
static_assert(!std::is_constructible_v<SystemInfo, sys_time<milliseconds>, milliseconds,
                                       Result<OsInfo>, Result<CpuInfo>, Result<MemoryInfo>,
                                       Result<milliseconds>, Result<std::string>>);

static_assert(std::is_same_v<decltype(&SystemProvider::read_os), Result<OsInfo> (SystemProvider::*)()>);
static_assert(std::is_same_v<decltype(&SystemProvider::read_cpu), Result<CpuInfo> (SystemProvider::*)()>);
static_assert(std::is_same_v<decltype(&SystemProvider::read_memory),
                             Result<MemoryInfo> (SystemProvider::*)()>);
static_assert(std::is_same_v<decltype(&SystemProvider::read_uptime),
                             Result<milliseconds> (SystemProvider::*)()>);
static_assert(std::is_same_v<decltype(&SystemProvider::read_hostname),
                             Result<std::string> (SystemProvider::*)()>);
static_assert(std::is_same_v<decltype(&SystemProvider::read_info),
                             Result<SystemInfo> (SystemProvider::*)()>);
static_assert(std::is_same_v<decltype(std::declval<SystemInfo>().started_at()), sys_time<milliseconds>>);
static_assert(std::is_same_v<decltype(std::declval<SystemInfo>().elapsed()), milliseconds>);
static_assert(std::is_same_v<decltype(std::declval<SystemInfo>().complete()), bool>);

constexpr auto os_section = []<typename T>(T&& report) -> decltype(std::declval<T>().os()) {
    return std::forward<T>(report).os();
};
constexpr auto cpu_section = []<typename T>(T&& report) -> decltype(std::declval<T>().cpu()) {
    return std::forward<T>(report).cpu();
};
constexpr auto memory_section = []<typename T>(T&& report) -> decltype(std::declval<T>().memory()) {
    return std::forward<T>(report).memory();
};
constexpr auto uptime_section = []<typename T>(T&& report) -> decltype(std::declval<T>().uptime()) {
    return std::forward<T>(report).uptime();
};
constexpr auto hostname_section = []<typename T>(T&& report) -> decltype(std::declval<T>().hostname()) {
    return std::forward<T>(report).hostname();
};

template <typename T, typename Accessor>
constexpr bool read_only_section =
    std::is_same_v<std::invoke_result_t<Accessor, const SystemInfo&>, const Result<T>&> &&
    std::is_same_v<std::invoke_result_t<Accessor, SystemInfo&>, const Result<T>&> &&
    !std::is_invocable_v<Accessor, SystemInfo&&> &&
    !std::is_invocable_v<Accessor, const SystemInfo&&>;

static_assert(read_only_section<OsInfo, decltype(os_section)>);
static_assert(read_only_section<CpuInfo, decltype(cpu_section)>);
static_assert(read_only_section<MemoryInfo, decltype(memory_section)>);
static_assert(read_only_section<milliseconds, decltype(uptime_section)>);
static_assert(read_only_section<std::string, decltype(hostname_section)>);

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        std::cerr << location.file_name() << '(' << location.line() << ") check failed\n";
        std::exit(EXIT_FAILURE);
    }
}

constexpr std::array operations{"system.os.read", "system.cpu.read", "system.memory.read",
                                "system.uptime.read", "system.hostname.read"};
constexpr auto reusable = MemoryAvailabilityMethod::immediately_reusable;
constexpr auto estimated = MemoryAvailabilityMethod::estimated_without_swapping;
constexpr std::uint64_t eight_gib = std::uint64_t{8} << 30;

class SimulatedProvider final : public SystemProvider {
public:
    Result<OsInfo> os = OsInfo{"Example", "Système", "x86-64", "2026"};
    Result<CpuInfo> cpu = CpuInfo{16, "Example CPU", 8};
    Result<MemoryInfo> memory = MemoryInfo{eight_gib, eight_gib / 2, estimated};
    Result<milliseconds> uptime = 10s;
    Result<std::string> hostname = "node.example";
    std::vector<std::string_view> calls;
    bool unchecked_memory = false;

    [[nodiscard]] Result<OsInfo> read_os() override { return read(0, os, validate_os); }
    [[nodiscard]] Result<CpuInfo> read_cpu() override { return read(1, cpu, validate_cpu); }
    [[nodiscard]] Result<MemoryInfo> read_memory() override {
        if (unchecked_memory) {
            calls.push_back(operations[2]);
            return memory;
        }
        return read(2, memory, validate_memory);
    }
    [[nodiscard]] Result<milliseconds> read_uptime() override {
        return read(3, uptime, validate_uptime);
    }
    [[nodiscard]] Result<std::string> read_hostname() override {
        return read(4, hostname, validate_hostname);
    }

private:
    template <typename T, typename Validator>
    Result<T> read(std::size_t section, const Result<T>& input, Validator validator) {
        calls.push_back(operations[section]);
        if (input) {
            auto validity = validator(*input);
            if (!validity) {
                return std::unexpected(std::move(validity).error());
            }
        }
        return input;
    }
};

Result<SystemInfo> read_report(SimulatedProvider& provider) {
    provider.calls.clear();
    const auto start = steady_clock::now();
    auto info = provider.read_info();
    const auto end = steady_clock::now();
    const std::vector<std::string_view> expected_calls(operations.begin(), operations.end());
    check(provider.calls == expected_calls);
    if (info) {
        check(info->elapsed() >= 0ms);
        check(info->elapsed() <= duration_cast<milliseconds>(end - start));
    }
    return info;
}

Error section_error(std::size_t section) {
    constexpr std::array codes{ErrorCode::unsupported, ErrorCode::permission_denied,
                               ErrorCode::unavailable, ErrorCode::timeout,
                               ErrorCode::internal_error};
    constexpr std::array messages{"OS unavailable to this provider", "CPU model read denied",
                                  "Memory source unavailable", "Uptime read timed out",
                                  "Hostname reader defect"};
    Error error{codes[section], NativeError{NativeErrorDomain::posix_errno,
                                           100u + static_cast<std::uint32_t>(section)}};
    check(error.try_set_message(messages[section]));
    if (section == 1) {
        check(error.try_set_operation("native.cpu.model"));
    }
    return error;
}

void check_error(const Error& actual, const Error& expected, std::string_view fallback_operation) {
    check(actual.code() == expected.code());
    check(actual.message() == expected.message());
    check(actual.operation() == (expected.operation().empty() ? fallback_operation
                                                               : expected.operation()));
    const auto native = actual.native_error();
    const auto expected_native = expected.native_error();
    check(native.has_value() == expected_native.has_value());
    if (native) {
        check(native->domain == expected_native->domain && native->value == expected_native->value);
    }
}

bool same_value(const OsInfo& a, const OsInfo& b) {
    return a.family == b.family && a.name == b.name &&
           a.native_architecture == b.native_architecture && a.version == b.version;
}

bool same_value(const CpuInfo& a, const CpuInfo& b) {
    return a.online_logical_processors == b.online_logical_processors &&
           a.model == b.model && a.physical_cores == b.physical_cores;
}

bool same_value(const MemoryInfo& a, const MemoryInfo& b) {
    return a.total_bytes == b.total_bytes && a.available_bytes == b.available_bytes &&
           a.availability_method == b.availability_method;
}

bool same_value(milliseconds a, milliseconds b) { return a == b; }
bool same_value(const std::string& a, const std::string& b) { return a == b; }

template <typename T>
void check_section(const Result<T>& actual, const Result<T>& expected, std::size_t section) {
    check(actual.has_value() == expected.has_value());
    if (actual) {
        check(same_value(*actual, *expected));
    } else {
        check_error(actual.error(), expected.error(), operations[section]);
    }
}

template <typename T>
void configure_section(Result<T>& input, unsigned mask, std::size_t section) {
    if ((mask & (1u << section)) == 0) {
        input = std::unexpected(section_error(section));
    }
}

void check_all_masks() {
    int complete = 0;
    int partial = 0;
    int failed = 0;
    for (unsigned mask = 0; mask < 32; ++mask) {
        SimulatedProvider provider;
        configure_section(provider.os, mask, 0);
        configure_section(provider.cpu, mask, 1);
        configure_section(provider.memory, mask, 2);
        configure_section(provider.uptime, mask, 3);
        configure_section(provider.hostname, mask, 4);
        const auto info = read_report(provider);
        check(info.has_value() == (mask != 0));
        if (!info) {
            check_error(info.error(), provider.os.error(), operations[0]);
            ++failed;
            continue;
        }
        check(info->complete() == (mask == 31));
        check_section(info->os(), provider.os, 0);
        check_section(info->cpu(), provider.cpu, 1);
        check_section(info->memory(), provider.memory, 2);
        check_section(info->uptime(), provider.uptime, 3);
        check_section(info->hostname(), provider.hostname, 4);
        if (info->complete()) {
            ++complete;
        } else {
            ++partial;
        }
    }
    check(complete == 1 && partial == 30 && failed == 1);
    std::cout << "Masks: " << complete << " complete, " << partial << " partial, "
              << failed << " total failure\n";
}

template <typename T, typename Accessor>
void check_invalid(Result<T> SimulatedProvider::* input, T value,
                   Result<T> (SystemProvider::*read)(), Accessor section) {
    SimulatedProvider provider;
    (provider.*input).value() = std::move(value);
    const auto direct = (provider.*read)();
    check(!direct && direct.error().code() == ErrorCode::unavailable);
    const auto info = read_report(provider);
    check(info && !info->complete());
    const auto& outcome = section(*info);
    check(!outcome && outcome.error().code() == ErrorCode::unavailable);
}

void check_invalid_measurements() {
    for (auto os : {OsInfo{"", "Name", "arch", {}}, OsInfo{"Family", "", "arch", {}},
                    OsInfo{"Family", "Name", "", {}}, OsInfo{"Family", "Name", "arch", ""}}) {
        check_invalid(&SimulatedProvider::os, std::move(os), &SystemProvider::read_os, os_section);
    }
    for (auto cpu : {CpuInfo{0, {}, {}}, CpuInfo{1, "", {}}, CpuInfo{1, {}, 0}}) {
        check_invalid(&SimulatedProvider::cpu, std::move(cpu), &SystemProvider::read_cpu, cpu_section);
    }
    for (auto memory : {MemoryInfo{0, 0, reusable}, MemoryInfo{eight_gib, eight_gib + 1, estimated},
                        MemoryInfo{1, 0, static_cast<MemoryAvailabilityMethod>(-1)}}) {
        check_invalid(&SimulatedProvider::memory, memory, &SystemProvider::read_memory,
                      memory_section);
    }
    check_invalid(&SimulatedProvider::uptime, -1ms, &SystemProvider::read_uptime, uptime_section);
    check_invalid(&SimulatedProvider::hostname, std::string{}, &SystemProvider::read_hostname,
                  hostname_section);

    SimulatedProvider provider;
    provider.memory = MemoryInfo{1, 2, estimated};
    provider.unchecked_memory = true;
    check(provider.read_memory().has_value());
    const auto info = read_report(provider);
    check(info && !info->complete());
    check(!info->memory());
    check_error(info->memory().error(), Error{ErrorCode::unavailable}, operations[2]);
}

void check_repeated_reads() {
    SimulatedProvider provider;
    provider.os->version.reset();
    provider.cpu->model.reset();
    provider.cpu->physical_cores.reset();
    provider.memory = MemoryInfo{eight_gib, eight_gib, estimated};
    provider.uptime = 0ms;
    check_section(provider.read_os(), provider.os, 0);
    check_section(provider.read_cpu(), provider.cpu, 1);
    check_section(provider.read_memory(), provider.memory, 2);
    check_section(provider.read_uptime(), provider.uptime, 3);
    const auto first = read_report(provider);
    check(first && first->complete());
    check_section(first->os(), provider.os, 0);
    check_section(first->cpu(), provider.cpu, 1);
    check_section(first->memory(), provider.memory, 2);
    check_section(first->uptime(), provider.uptime, 3);
    check_section(first->hostname(), provider.hostname, 4);

    provider.os->name = "Changed";
    // Simulate an OS-level failure reading the optional model after invocation is authorized.
    provider.cpu = std::unexpected(section_error(1));
    provider.memory = MemoryInfo{eight_gib, 0, reusable};
    provider.uptime = 1ms;
    provider.hostname = "changed.example";
    const auto cpu = provider.read_cpu();
    check_section(cpu, provider.cpu, 1);
    check_section(provider.read_memory(), provider.memory, 2);
    check_section(provider.read_hostname(), provider.hostname, 4);

    const auto second = read_report(provider);
    check(second && !second->complete());
    check_section(second->os(), provider.os, 0);
    check_section(second->cpu(), provider.cpu, 1);
    check_section(second->memory(), provider.memory, 2);
    check_section(second->uptime(), provider.uptime, 3);
    check_section(second->hostname(), provider.hostname, 4);
    check(first->complete() && first->os()->name == "Système" && !first->cpu()->model);
    check(first->memory()->available_bytes == eight_gib && *first->uptime() == 0ms &&
          *first->hostname() == "node.example");
}

} // namespace

int main() {
    check_all_masks();
    check_invalid_measurements();
    check_repeated_reads();
    std::cout << UNIVERSAL_TEST_PLATFORM << ' ' << UNIVERSAL_TEST_CONFIGURATION
              << " sizes (bytes): OsInfo=" << sizeof(OsInfo) << ", CpuInfo=" << sizeof(CpuInfo)
              << ", MemoryInfo=" << sizeof(MemoryInfo) << ", SystemInfo=" << sizeof(SystemInfo)
              << ", Result<SystemInfo>=" << sizeof(Result<SystemInfo>) << '\n';
}
