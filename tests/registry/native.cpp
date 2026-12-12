#include "check.hpp"
#include <universal/native_system_provider.hpp>
#include <universal/system_registry.hpp>

int main() {
    using namespace registry_test;
    int made = 0;
    RegistryOptions config{system_contracts(), {}, grant};
    config.providers.push_back(system_provider([&] {
        ++made;
        return make_native_system_provider();
    }));
    Host host{std::move(config)};
    const auto seen = host.registry->list(user);
    check(seen && seen->size() == 6 && !made);
    const auto result = host.registry->invoke<SystemInfoRead>(user, {"system.native", "default"});
    check(result && result->complete() && made == 1);
    std::cout << "Native aggregate complete, one lazy activation\n";
}
