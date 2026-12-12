#include <universal/system_registry.hpp>

namespace universal {
namespace {
Requirements read(std::string_view id) {
    return {OperationKind::read, {std::string{id}}, {std::string{id}}};
}
} // namespace

Requirements SystemOsRead::requirements() {
    return read(id);
}
Requirements SystemCpuRead::requirements() {
    return read(id);
}
Requirements SystemMemoryRead::requirements() {
    return read(id);
}
Requirements SystemUptimeRead::requirements() {
    return read(id);
}
Requirements SystemHostnameRead::requirements() {
    return read(id);
}

Requirements SystemInfoRead::requirements() {
    auto result = read(id);
    const auto include = [&]<class C>() {
        result.members.push_back({std::string{C::id}, C::version});
        result.effects.emplace_back(C::id);
        result.permissions.emplace_back(C::id);
    };
    include.operator()<SystemOsRead>();
    include.operator()<SystemCpuRead>();
    include.operator()<SystemMemoryRead>();
    include.operator()<SystemUptimeRead>();
    include.operator()<SystemHostnameRead>();
    return result;
}

std::vector<Contract> system_contracts() {
    return {Contract::define<SystemOsRead>(),       Contract::define<SystemCpuRead>(),
            Contract::define<SystemMemoryRead>(),   Contract::define<SystemUptimeRead>(),
            Contract::define<SystemHostnameRead>(), Contract::define<SystemInfoRead>()};
}

Provider system_provider(std::function<Result<std::unique_ptr<SystemProvider>>()> factory,
                         std::string_view id, std::string_view instance) {
    Provider::Factory<SystemProvider> create;
    if (factory)
        create = [make = std::move(factory)](std::stop_token) { return make(); };
    return Provider::define<SystemProvider>(
        id, instance, std::move(create),
        {Binding::bind<SystemOsRead, SystemProvider, &SystemProvider::read_os>(),
         Binding::bind<SystemCpuRead, SystemProvider, &SystemProvider::read_cpu>(),
         Binding::bind<SystemMemoryRead, SystemProvider, &SystemProvider::read_memory>(),
         Binding::bind<SystemUptimeRead, SystemProvider, &SystemProvider::read_uptime>(),
         Binding::bind<SystemHostnameRead, SystemProvider, &SystemProvider::read_hostname>(),
         Binding::bind<SystemInfoRead, SystemProvider, &SystemProvider::read_info>()});
}

} // namespace universal
