#pragma once

#include <universal/registry.hpp>
#include <universal/system_provider.hpp>

namespace universal {

struct SystemOsRead : PublicOutput<OsInfo> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.os.read";
    static constexpr ContractVersion version{0, 1, 0};
    static Requirements requirements();
};

struct SystemCpuRead : PublicOutput<CpuInfo> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.cpu.read";
    static constexpr ContractVersion version{0, 1, 0};
    static Requirements requirements();
};

struct SystemMemoryRead : PublicOutput<MemoryInfo> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.memory.read";
    static constexpr ContractVersion version{0, 1, 0};
    static Requirements requirements();
};

struct SystemUptimeRead : PublicOutput<std::chrono::milliseconds> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.uptime.read";
    static constexpr ContractVersion version{0, 1, 0};
    static Requirements requirements();
};

struct SystemHostnameRead : PublicOutput<std::string> {
    using Input = NoInput;
    static constexpr std::string_view id = "system.hostname.read";
    static constexpr ContractVersion version{0, 1, 0};
    static Requirements requirements();
};

struct SystemInfoRead {
    using Input = NoInput;
    using Output = SystemInfo;
    static constexpr std::string_view id = "system.info.read";
    static constexpr ContractVersion version{0, 1, 0};
    static Requirements requirements();
    static SystemInfo project(SystemInfo&& report, bool disclose) {
        return std::move(report).redacted(disclose);
    }
};

/// The six contracts are independent of any compiled implementation.
[[nodiscard]] std::vector<Contract> system_contracts();

/// Wrap a trusted DD002 factory. The host supplies make_native_system_provider when available.
[[nodiscard]] Provider
system_provider(std::function<Result<std::unique_ptr<SystemProvider>>()> factory,
                std::string_view id = "system.native", std::string_view instance = "default");

} // namespace universal
