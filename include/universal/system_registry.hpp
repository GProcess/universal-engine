#pragma once

#include <universal/registry.hpp>
#include <universal/system_provider.hpp>

namespace universal {

/// Read local OS identity without an explicit target.
struct SystemOsRead : PublicOutput<OsInfo> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.os.read";
    static constexpr ContractVersion version{0, 1, 0};
    /// Return owned effects and required permissions. Construction may allocate.
    static Requirements requirements();
};

/// Read system-visible processor counts and optional details.
struct SystemCpuRead : PublicOutput<CpuInfo> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.cpu.read";
    static constexpr ContractVersion version{0, 1, 0};
    /// Return owned effects and required permissions. Construction may allocate.
    static Requirements requirements();
};

/// Read physical memory figures with availability semantics.
struct SystemMemoryRead : PublicOutput<MemoryInfo> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.memory.read";
    static constexpr ContractVersion version{0, 1, 0};
    /// Return owned effects and required permissions. Construction may allocate.
    static Requirements requirements();
};

/// Read suspend-inclusive uptime in milliseconds.
struct SystemUptimeRead : PublicOutput<std::chrono::milliseconds> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.uptime.read";
    static constexpr ContractVersion version{0, 1, 0};
    /// Return owned effects and required permissions. Construction may allocate.
    static Requirements requirements();
};

/// Read the local name. Never use it to authenticate a caller.
struct SystemHostnameRead : PublicOutput<std::string> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.hostname.read";
    static constexpr ContractVersion version{0, 1, 0};
    /// Return owned effects and required permissions. Construction may allocate.
    static Requirements requirements();
};

/// Authorize all five members before one collection on the selected instance.
struct SystemInfoRead {
    using Input = NoInput;
    using Output = SystemInfo;
    static constexpr std::string_view id = "system.info.read";
    static constexpr ContractVersion version{0, 1, 0};
    /// Return owned effects and required permissions. Construction may allocate.
    static Requirements requirements();
    /// Consume the report. Strip section details and expose codes only when authorized.
    static SystemInfo project(SystemInfo&& report, bool disclose) {
        return std::move(report).redacted(disclose);
    }
};

/// The six contracts are independent of any compiled implementation.
[[nodiscard]] std::vector<Contract> system_contracts();

/// Wrap a trusted DD002 factory. The host supplies make_native_system_provider when available.
/// Copy the key and own the factory. The default instance is lazy and optional.
/// Assembly may allocate. Do not retain provider access after transferring ownership.
[[nodiscard]] Provider
system_provider(std::function<Result<std::unique_ptr<SystemProvider>>()> factory,
                std::string_view id = "system.native", std::string_view instance = "default");

} // namespace universal
