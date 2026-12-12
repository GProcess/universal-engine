#include "check.hpp"
#include <universal/system_registry.hpp>

namespace {
using namespace registry_test;

struct Model final : SystemProvider {
    std::string& reads;
    int& mask;
    Model(std::string& trace, int& failures) : reads(trace), mask(failures) {
    }

    template <class T> Result<T> read(char label, int bit, T value) {
        reads += label;
        if ((mask & bit) == 0)
            return value;
        Error error{bit == 1 ? Code::unsupported : Code::unavailable,
                    NativeError{NativeErrorDomain::posix_errno, 123}};
        check(error.try_set_message("private") && error.try_set_operation("private"));
        return std::unexpected{std::move(error)};
    }
    Result<OsInfo> read_os() override {
        return read('o', 1, OsInfo{"family", "name", "arch", {}});
    }
    Result<CpuInfo> read_cpu() override {
        return read('c', 2, CpuInfo{4, {}, 2});
    }
    Result<MemoryInfo> read_memory() override {
        return read('m', 4,
                    MemoryInfo{100, 30, MemoryAvailabilityMethod::estimated_without_swapping});
    }
    Result<std::chrono::milliseconds> read_uptime() override {
        return read('u', 8, 20ms);
    }
    Result<std::string> read_hostname() override {
        return read('h', 16, std::string{"local"});
    }
};

void sanitized(const Error& error, Code code) {
    check(error.code() == code && error.operation().empty() && error.message().empty() &&
          !error.native_error());
}

} // namespace
int main() {
    using namespace registry_test;
    int made = 0, mask = 0;
    std::string reads;
    bool visible = false, allowed = false, disclose = false;
    RegistryOptions config{system_contracts(), {}, [&](const AccessRequest& r) {
                               if (r.access == Access::disclose_codes && !disclose)
                                   return Decision::deny;
                               if (r.capability == SystemHostnameRead::id &&
                                   ((r.access == Access::inspect && !visible) ||
                                    (r.access == Access::invoke && !allowed)))
                                   return Decision::deny;
                               return Decision::allow;
                           }};
    config.providers.push_back(system_provider(
        [&]() -> Result<std::unique_ptr<SystemProvider>> {
            ++made;
            return std::make_unique<Model>(reads, mask);
        },
        "test.system"));
    Host host{std::move(config)};
    auto& registry = *host.registry;
    check(registry.list(user)->size() == 4);
    check_error(registry.describe(user, SystemInfoRead::id), Code::permission_denied);
    visible = true;
    const auto info = registry.describe(user, SystemInfoRead::id);
    check(info && info->contract.requirements.members.size() == 5 &&
          info->contract.output == typeid(SystemInfo) &&
          info->availability == Availability::unknown);
    check_error(registry.invoke<SystemInfoRead>(user), Code::permission_denied);
    check(!made && reads.empty());
    allowed = true;
    check(registry.invoke<SystemOsRead>(user)->family == "family");
    check(registry.invoke<SystemCpuRead>(user)->physical_cores == 2u);
    check(registry.invoke<SystemMemoryRead>(user)->available_bytes == 30);
    check(registry.invoke<SystemUptimeRead>(user) == 20ms);
    check(registry.invoke<SystemHostnameRead>(user) == "local");
    check(reads == "ocmuh" && made == 1);
    reads.clear();
    auto full = registry.invoke<SystemInfoRead>(user);
    check(full && full->complete() && full->elapsed() >= 0ms && reads == "ocmuh");
    allowed = false;
    reads.clear();
    check_error(registry.invoke<SystemInfoRead>(user), Code::permission_denied);
    check(reads.empty());
    allowed = true;
    mask = 1;
    auto partial = registry.invoke<SystemInfoRead>(user);
    check(partial && !partial->complete() && reads == "ocmuh" && partial->hostname() == "local");
    sanitized(partial->os().error(), Code::unavailable);
    disclose = true;
    reads.clear();
    mask = 30;
    auto rest = registry.invoke<SystemInfoRead>(user);
    check(rest && rest->os() && reads == "ocmuh");
    sanitized(rest->cpu().error(), Code::unavailable);
    sanitized(rest->memory().error(), Code::unavailable);
    sanitized(rest->uptime().error(), Code::unavailable);
    sanitized(rest->hostname().error(), Code::unavailable);
    reads.clear();
    mask = 31;
    const auto none = registry.invoke<SystemInfoRead>(user);
    check(!none && reads == "ocmuh");
    sanitized(none.error(), Code::unsupported);
    const auto cpu = registry.invoke<SystemCpuRead>(user);
    check(!cpu);
    sanitized(cpu.error(), Code::unavailable);
    check(registry.describe(user, SystemCpuRead::id)->availability == Availability::unavailable);
    check(registry.describe(user, SystemMemoryRead::id)->availability == Availability::available);
    mask = 0;
    check(registry.invoke<SystemCpuRead>(user).has_value() && made == 1);
    check(registry.diagnostics()->providers[0].first_failure->native_error()->value == 123);
}
