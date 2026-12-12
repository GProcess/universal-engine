#include <universal/system_registry.hpp>

#include <iostream>

namespace {
using namespace universal;

// Synthetic data only. The optional OS version is absent. Hostname acquisition fails.
struct Fixture final : SystemProvider {
    Result<OsInfo> read_os() override { return OsInfo{"demo", "Demo", "x86_64", {}}; }
    Result<CpuInfo> read_cpu() override { return CpuInfo{2, {}, {}}; }
    Result<MemoryInfo> read_memory() override {
        return MemoryInfo{1024, 512, MemoryAvailabilityMethod::immediately_reusable};
    }
    Result<std::chrono::milliseconds> read_uptime() override {
        return std::chrono::milliseconds{42};
    }
    Result<std::string> read_hostname() override {
        return std::unexpected{Error{ErrorCode::unsupported}};
    }
};

Decision policy(const Caller& reader, const AccessRequest& request) {
    if (request.caller != &reader)
        return Decision::deny;
    // The host grants this one principal all six synthetic reads on both fixtures.
    // It may see the entire resolution scope but cannot see provider error codes.
    if (request.access == Access::resolve_scope && request.capability == SystemInfoRead::id)
        return Decision::allow;
    if (request.target.provider != "demo.system" ||
        (request.target.instance != "one" && request.target.instance != "two"))
        return Decision::deny;
    if (request.access == Access::inspect || request.access == Access::activate ||
        request.access == Access::invoke)
        return Decision::allow;
    return Decision::deny;
}

bool exercise(Registry& access, const Caller& reader) {
    const Selector exact{"demo.system", "one"};
    const Caller guest{};
    auto denied = access.invoke<SystemInfoRead>(guest, exact);
    if (denied || denied.error().code() != ErrorCode::permission_denied)
        return false;
    auto ambiguous = access.invoke<SystemInfoRead>(reader);
    if (ambiguous || ambiguous.error().code() != ErrorCode::ambiguous)
        return false;
    auto report = access.invoke<SystemInfoRead>(reader, exact);
    if (!report || report->complete() || !report->os() || report->os()->version ||
        !report->cpu() || report->hostname())
        return false;
    std::cout << error_code_name(denied.error().code()) << ' '
              << error_code_name(ambiguous.error().code()) << " partial "
              << report->cpu()->online_logical_processors << ' '
              << error_code_name(report->hostname().error().code()) << '\n';
    return report->hostname().error().code() == ErrorCode::unavailable;
}
} // namespace

int main() {
    using namespace universal;
    const Caller reader{};
    RegistryOptions options{system_contracts(), {}, [&](const AccessRequest& request) {
                                return policy(reader, request);
                            }};
    for (auto key : {"one", "two"})
        options.providers.push_back(system_provider(
            []() -> Result<std::unique_ptr<SystemProvider>> { return std::make_unique<Fixture>(); },
            "demo.system", key));
    auto registry = make_registry(std::move(options));
    if (!registry)
        return 1;
    auto& access = **registry;
    std::vector<RuntimeComponentEntry> entries;
    entries.push_back({std::move(*registry)});
    auto runtime = make_runtime({}, std::move(entries));
    if (!runtime)
        return 2;
    auto started = (*runtime)->start();
    if (!started || *started != StartOutcome::running)
        return 3;
    const bool ok = exercise(access, reader);
    const auto request = (*runtime)->request_stop();
    const auto finished = (*runtime)->finish_stop();
    if (request != StopRequestOutcome::accepted || !finished)
        return 4;
    return ok ? 0 : 5;
}
