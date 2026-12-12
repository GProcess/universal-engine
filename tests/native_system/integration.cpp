#include <universal/native_system_provider.hpp>

#include "check.hpp"

#include <chrono>
#include <string_view>

namespace {

using namespace universal;
using native_test::check;
using namespace std::chrono;

#if defined(_WIN32)
constexpr std::string_view platform = "Windows x64";
constexpr std::string_view family = "windows";
constexpr auto method = MemoryAvailabilityMethod::immediately_reusable;
#else
constexpr std::string_view platform = "Linux x64";
constexpr std::string_view family = "linux";
constexpr auto method = MemoryAvailabilityMethod::estimated_without_swapping;
#endif

template <typename T> void check_success(const Result<T>& result, std::string_view read) {
    if (!result) {
        std::cerr << read << " failed (" << error_code_name(result.error().code()) << ")\n";
    }
    check(result.has_value());
}

template <typename Read> auto timed(std::string_view name, Read read) {
    const auto start = steady_clock::now();
    auto result = read();
    const auto elapsed_us = duration<double, std::micro>(steady_clock::now() - start).count();
    std::cout << name << ' ' << elapsed_us << " us\n";
    return result;
}

void check_os(const OsInfo& os) {
    check(validate_os(os).has_value());
    check(os.family == family && os.native_architecture == "x86-64");
    if (family == "windows") {
        check(os.name == "Windows" && !os.version);
    }
}

void check_cpu(const CpuInfo& cpu) {
    check(validate_cpu(cpu).has_value() && !cpu.model);
    check(!cpu.physical_cores || *cpu.physical_cores <= cpu.online_logical_processors);
}

void check_memory(const MemoryInfo& memory) {
    check(validate_memory(memory).has_value() && memory.availability_method == method);
}

} // namespace

int main() {
    std::cout << platform << " real environment, steady clock, one sample per operation\n";
    auto provider = make_native_system_provider();
    check_success(provider, "factory");
    check(*provider != nullptr);

    auto os = timed("system.os.read", [&] { return (*provider)->read_os(); });
    auto cpu = timed("system.cpu.read", [&] { return (*provider)->read_cpu(); });
    auto memory = timed("system.memory.read", [&] { return (*provider)->read_memory(); });
    auto uptime = timed("system.uptime.read", [&] { return (*provider)->read_uptime(); });
    auto hostname = timed("system.hostname.read", [&] { return (*provider)->read_hostname(); });
    check_success(os, "system.os.read");
    check_success(cpu, "system.cpu.read");
    check_success(memory, "system.memory.read");
    check_success(uptime, "system.uptime.read");
    check_success(hostname, "system.hostname.read");
    check_os(*os);
    check_cpu(*cpu);
    check_memory(*memory);
    check(validate_uptime(*uptime).has_value());
    check(validate_hostname(*hostname).has_value());

    auto info = timed("system.info.read", [&] { return (*provider)->read_info(); });
    check_success(info, "system.info.read");
    check_success(info->os(), "aggregate OS");
    check_success(info->cpu(), "aggregate CPU");
    check_success(info->memory(), "aggregate memory");
    check_success(info->uptime(), "aggregate uptime");
    check_success(info->hostname(), "aggregate hostname");
    check(info->complete() && info->elapsed() >= milliseconds::zero());
    auto name_copy = *hostname;
    auto os_copy = info->os()->name;
    provider->reset();

    check(*hostname == name_copy && info->os()->name == os_copy);
    check_os(*info->os());
    check_cpu(*info->cpu());
    check_memory(*info->memory());
    check(validate_uptime(*info->uptime()).has_value());
    check(validate_hostname(*info->hostname()).has_value());
    std::cout << "Factory, five valid direct reads and complete aggregate passed\n";
}
