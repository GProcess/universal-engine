#pragma once

#include <universal/result.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace universal {

/// OS identity, distinct from kernel identity and process architecture. Text is owned UTF-8.
struct OsInfo {
    std::string family;
    std::string name;
    std::string native_architecture;
    std::optional<std::string> version; ///< Published OS version, when known.
};

/// CPU information visible to the system. Processor count does not describe scheduling limits.
struct CpuInfo {
    std::uint32_t online_logical_processors;
    std::optional<std::string> model; ///< Owned UTF-8.
    std::optional<std::uint32_t> physical_cores; ///< Present only when reliably known.
};

/// Distinguish directly reusable bytes from an estimate that avoids swapping.
enum class MemoryAvailabilityMethod {
    immediately_reusable,
    estimated_without_swapping,
};

/// Usable physical memory and the system's availability metric, both measured in bytes.
struct MemoryInfo {
    std::uint64_t total_bytes;
    std::uint64_t available_bytes;
    MemoryAvailabilityMethod availability_method;
};

/// Validate measurement invariants, returning unavailable on a malformed value.
/// Producers also validate the encoding and semantics of external text before returning success.
[[nodiscard]] Result<void> validate_os(const OsInfo& info);
/// Reject zero counts or a present but empty model with unavailable.
[[nodiscard]] Result<void> validate_cpu(const CpuInfo& info);
/// Require a positive total, available bytes at most total and a known method.
[[nodiscard]] Result<void> validate_memory(const MemoryInfo& info);
/// Zero is valid. Negative duration gives unavailable.
[[nodiscard]] Result<void> validate_uptime(std::chrono::milliseconds uptime);
/// Check nonemptiness only. The producer owns encoding and privacy checks.
[[nodiscard]] Result<void> validate_hostname(const std::string& hostname);

/// Owns the outcomes of a sequential read with at least one successful section.
/// Section access borrows from a live lvalue report. Destruction or moving from the report
/// invalidates those borrows. Inspect measurements only on reports that have not been moved from.
class SystemInfo {
public:
    SystemInfo(const SystemInfo&) = default;
    SystemInfo(SystemInfo&&) = default;

    /// UTC start of sampling. Individual sections are sampled at different times.
    [[nodiscard]] std::chrono::sys_time<std::chrono::milliseconds> started_at() const {
        return started_at_;
    }

    /// Nonnegative duration measured by a steady clock, in whole milliseconds.
    [[nodiscard]] std::chrono::milliseconds elapsed() const { return elapsed_; }

    /// True if every section succeeded, including successes with absent optional fields.
    [[nodiscard]] bool complete() const;

    /// Consume an owned report, stripping all section diagnostics. Withhold codes by default.
    [[nodiscard]] SystemInfo redacted(bool disclose_codes = false) &&;

    /// Borrow the OS result, including any section failure.
    [[nodiscard]] const Result<OsInfo>& os() const & { return os_; }
    /// Borrow the CPU result. A missing model alone does not imply failure.
    [[nodiscard]] const Result<CpuInfo>& cpu() const & { return cpu_; }
    /// Borrow system memory figures or their failure. Process limits are separate.
    [[nodiscard]] const Result<MemoryInfo>& memory() const & { return memory_; }
    /// Borrow the uptime result including suspend on success.
    [[nodiscard]] const Result<std::chrono::milliseconds>& uptime() const & { return uptime_; }
    /// Borrow the local name or its failure. Control disclosure independently.
    [[nodiscard]] const Result<std::string>& hostname() const & { return hostname_; }

    const Result<OsInfo>& os() const && = delete;
    const Result<CpuInfo>& cpu() const && = delete;
    const Result<MemoryInfo>& memory() const && = delete;
    const Result<std::chrono::milliseconds>& uptime() const && = delete;
    const Result<std::string>& hostname() const && = delete;

private:
    friend class SystemProvider;

    SystemInfo(std::chrono::sys_time<std::chrono::milliseconds> started_at,
               std::chrono::milliseconds elapsed, Result<OsInfo>&& os, Result<CpuInfo>&& cpu,
               Result<MemoryInfo>&& memory, Result<std::chrono::milliseconds>&& uptime,
               Result<std::string>&& hostname);

    std::chrono::sys_time<std::chrono::milliseconds> started_at_;
    std::chrono::milliseconds elapsed_;
    Result<OsInfo> os_;
    Result<CpuInfo> cpu_;
    Result<MemoryInfo> memory_;
    Result<std::chrono::milliseconds> uptime_;
    Result<std::string> hostname_;
};

/// Synchronous reads of the running provider's environment. Virtualization can expose different
/// views across metrics. Reads use local sources without DNS lookup or privilege elevation.
/// Callers serialize access to a provider instance unless its implementation guarantees otherwise.
/// Successful sections own valid measurements. An optional field can be absent, but a failure
/// reading it fails its section. Preserve known errors and use unsupported for omitted operations.
/// Runtime callers must authorize all effects before activating or invoking the provider.
class SystemProvider {
public:
    virtual ~SystemProvider() = default;

    /// Read OS identity and native architecture, independently of process architecture.
    [[nodiscard]] virtual Result<OsInfo> read_os() = 0;
    /// Read positive online logical count and reliable optional details.
    [[nodiscard]] virtual Result<CpuInfo> read_cpu() = 0;
    /// Read usable physical total and available bytes with the availability method.
    [[nodiscard]] virtual Result<MemoryInfo> read_memory() = 0;

    /// Elapsed system uptime including suspend, in nonnegative milliseconds.
    [[nodiscard]] virtual Result<std::chrono::milliseconds> read_uptime() = 0;

    /// Nonempty owned UTF-8 local name as supplied by the system, including any suffix.
    [[nodiscard]] virtual Result<std::string> read_hostname() = 0;

    /// Reads each section once in declaration order. Retains section failures in the report.
    /// If every section fails, returns the OS section's error. Exceptions propagate.
    [[nodiscard]] Result<SystemInfo> read_info();
};

} // namespace universal
