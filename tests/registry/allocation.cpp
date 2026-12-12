#include "check.hpp"
#include <universal/system_registry.hpp>

#include <cstdlib>
#include <new>

namespace {
constinit thread_local std::size_t allocations{}, fail_size{};
}

void* operator new(std::size_t size) {
    ++allocations;
    if (fail_size && size >= fail_size) {
        fail_size = 0;
        throw std::bad_alloc{};
    }
    if (auto* memory = std::malloc(size ? size : 1))
        return memory;
    throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept {
    std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept {
    std::free(memory);
}

namespace {
using namespace registry_test;

void faults() {
    Probe probe;
    auto config = options(probe);
    fail_size = sizeof(RegistryOptions);
    check_error(make_registry(std::move(config)), Code::resource_exhausted);
    check(!fail_size && !probe.made);

    config = options(probe);
    config.limits.operations = config.limits.per_instance = 1;
    Host host{std::move(config)};
    fail_size = sizeof(ProviderDiagnostics);
    check_error(host.registry->diagnostics(), Code::resource_exhausted);
    check(!fail_size && host.registry->diagnostics()->providers.size() == 1);
    fail_size = sizeof(Description);
    check_error(host.registry->list(user), Code::resource_exhausted);
    check(!fail_size && host.registry->list(user)->size() == 1);

    probe.run = [](int, std::stop_token) {
        std::string text(4096, 'x');
        return int(text.size());
    };
    fail_size = 4096;
    check_error(host.call(), Code::resource_exhausted);
    check(!fail_size && host.call() == 4096 && probe.made == 1);
}

// Test-only names let the probe populate an index without thousands of template specializations.
struct Synthetic : Sample {
    static inline std::string_view id;
};

RegistryOptions synthetic(Probe& probe, std::size_t count) {
    RegistryOptions config{{}, {}, grant};
    std::vector<Binding> bindings;
    config.contracts.reserve(count);
    bindings.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto id = std::string{"test.s"} + std::to_string(i);
        Synthetic::id = id;
        config.contracts.push_back(Contract::define<Synthetic>());
        bindings.push_back(binding<Synthetic>());
    }
    Synthetic::id = {};
    if (count)
        config.providers.push_back(provider(probe, "test", "one", std::move(bindings)));
    return config;
}

using Clock = std::chrono::steady_clock;
std::uint64_t consumed{};

template <class F> void measure(std::string_view label, int count, F operation) {
    const auto before = allocations;
    const auto start = Clock::now();
    for (int i = 0; i < count; ++i)
        consumed += static_cast<std::uint64_t>(operation(i));
    const auto elapsed = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
    const auto calls = allocations - before;
    std::cout << label << " n=" << count << " ns/op=" << elapsed / count
              << " allocations_total=" << calls << '\n';
}

void benchmarks() {
    std::cout << "bytes Registry " << sizeof(Registry) << " RegistryOptions "
              << sizeof(RegistryOptions) << " Contract " << sizeof(Contract) << " Binding "
              << sizeof(Binding) << " Provider " << sizeof(Provider) << " Description "
              << sizeof(Description) << " RegistryDiagnostics " << sizeof(RegistryDiagnostics)
              << " SystemInfo " << sizeof(SystemInfo) << '\n';
    const std::string control(128, 'x');
    measure("control", 10, [&](int) {
        Error error{Code::internal_error};
        return error.try_set_message(control);
    });
    Probe probe;
    for (std::size_t n : {0u, 1u, 6u, 100u, 1000u, 4096u}) {
        std::cout << "contracts=" << n << '\n';
        // Prepare input outside the measured interval. Exclude destruction of the registry.
        const int repeats = n > 100 ? 5 : 50;
        double elapsed = 0;
        std::size_t calls = 0;
        for (int i = 0; i < repeats; ++i) {
            auto config = synthetic(probe, n);
            const auto before = allocations;
            const auto start = Clock::now();
            auto made = make_registry(std::move(config));
            elapsed += std::chrono::duration<double, std::nano>(Clock::now() - start).count();
            calls += allocations - before;
            check(made.has_value());
            consumed += made.value()->requires_essential();
        }
        std::cout << "construct n=" << repeats << " ns/op=" << elapsed / repeats
                  << " allocations_total=" << calls << '\n';
        if (n < 6)
            continue;
        Host host{synthetic(probe, n)};
        std::vector<std::string> ids;
        for (std::size_t i = 0; i < n; ++i)
            ids.push_back(std::string{"test.s"} + std::to_string(i));
        measure("miss", 10000, [&](int) {
            return host.registry->describe(user, "test.absent").error().code() == Code::not_found;
        });
        measure("describe", 10000, [&](int i) {
            return host.registry->describe(user, ids[static_cast<std::size_t>(i) % n])
                .value()
                .contract.id.size();
        });
    }

    auto instance = std::make_unique<Counter>(probe);
    measure("direct", 50000, [&](int i) { return instance->sample(i, {}).value(); });
    auto config = options(probe);
    config.providers.front() = Provider::define<Counter>(
        "test", "one",
        [&](auto) -> Result<std::unique_ptr<Counter>> { return std::move(instance); }, {binding()});
    Host host{std::move(config)};
    measure("lazy", 1, [&](int) { return host.call().value(); });
    measure("warm", 50000,
            [&](int i) { return host.registry->invoke<Sample>(user, {}, i).value(); });
    std::cout << "checksum=" << consumed << '\n';
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view{argv[1]} == "--measure")
        benchmarks();
    else
        faults();
}
