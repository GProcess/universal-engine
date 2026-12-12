#include <universal/system_provider.hpp>

#include <expected>
#include <string_view>
#include <utility>

namespace universal {
namespace {

Result<void> validate(bool valid) {
    if (!valid) {
        return std::unexpected(Error{ErrorCode::unavailable});
    }
    return {};
}

template <typename T, typename Validator>
Result<T> validate_section(Result<T> section, Validator validator, std::string_view operation) {
    if (section) {
        auto validity = validator(*section);
        if (!validity) {
            section = std::unexpected(std::move(validity).error());
        }
    }
    if (!section && section.error().operation().empty()) {
        (void)section.error().try_set_operation(operation);
    }
    return section;
}

} // namespace

Result<void> validate_os(const OsInfo& info) {
    return validate(!info.family.empty() && !info.name.empty() &&
                    !info.native_architecture.empty() && (!info.version || !info.version->empty()));
}

Result<void> validate_cpu(const CpuInfo& info) {
    return validate(info.online_logical_processors > 0 && (!info.model || !info.model->empty()) &&
                    (!info.physical_cores || *info.physical_cores > 0));
}

Result<void> validate_memory(const MemoryInfo& info) {
    return validate(info.total_bytes > 0 && info.available_bytes <= info.total_bytes &&
                    (info.availability_method == MemoryAvailabilityMethod::immediately_reusable ||
                     info.availability_method ==
                         MemoryAvailabilityMethod::estimated_without_swapping));
}

Result<void> validate_uptime(std::chrono::milliseconds uptime) {
    return validate(uptime >= std::chrono::milliseconds::zero());
}

Result<void> validate_hostname(const std::string& hostname) {
    return validate(!hostname.empty());
}

SystemInfo::SystemInfo(std::chrono::sys_time<std::chrono::milliseconds> started_at,
                       std::chrono::milliseconds elapsed, Result<OsInfo>&& os,
                       Result<CpuInfo>&& cpu, Result<MemoryInfo>&& memory,
                       Result<std::chrono::milliseconds>&& uptime, Result<std::string>&& hostname)
    : started_at_(started_at), elapsed_(elapsed), os_(std::move(os)), cpu_(std::move(cpu)),
      memory_(std::move(memory)), uptime_(std::move(uptime)), hostname_(std::move(hostname)) {}

SystemInfo SystemInfo::redacted(bool disclose_codes) && {
    const auto filter = [disclose_codes](auto& section) {
        if (!section) {
            const auto code = section.error().code();
            section.error() = Error{
                disclose_codes && !error_code_name(code).empty() ? code : ErrorCode::unavailable};
        }
    };
    filter(os_);
    filter(cpu_);
    filter(memory_);
    filter(uptime_);
    filter(hostname_);
    return std::move(*this);
}

bool SystemInfo::complete() const {
    return os_ && cpu_ && memory_ && uptime_ && hostname_;
}

Result<SystemInfo> SystemProvider::read_info() {
    using namespace std::chrono;
    const auto start = steady_clock::now();
    const auto started_at = floor<milliseconds>(system_clock::now());

    auto os = validate_section(read_os(), validate_os, "system.os.read");
    auto cpu = validate_section(read_cpu(), validate_cpu, "system.cpu.read");
    auto memory = validate_section(read_memory(), validate_memory, "system.memory.read");
    auto uptime = validate_section(read_uptime(), validate_uptime, "system.uptime.read");
    auto hostname = validate_section(read_hostname(), validate_hostname, "system.hostname.read");
    const auto elapsed = duration_cast<milliseconds>(steady_clock::now() - start);

    if (!os && !cpu && !memory && !uptime && !hostname) {
        return std::unexpected(std::move(os).error());
    }
    return SystemInfo{started_at, elapsed, std::move(os), std::move(cpu), std::move(memory),
                      std::move(uptime), std::move(hostname)};
}

} // namespace universal
