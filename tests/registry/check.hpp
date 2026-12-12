#pragma once

#include "../runtime/check.hpp"
#include <universal/registry.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <semaphore>
#include <string>
#include <thread>

namespace registry_test {
using namespace runtime_test;
using namespace std::chrono_literals;
using Code = ErrorCode;
using Requirement = ComponentRequirement;

inline const Caller user{}, other{};
inline Decision grant(const AccessRequest&) {
    return Decision::allow;
}

struct Sample : PublicOutput<int> {
    using Input = int;
    static constexpr std::string_view id = "test.sample";
    static constexpr ContractVersion version{1, 2, 3};
    static Requirements requirements() {
        return {OperationKind::read, {"sample"}, {"observe"}};
    }
};

struct Probe {
    std::atomic<int> made{}, read{}, closed{}, destroyed{};
    std::function<Result<int>(int, std::stop_token)> run;
    std::function<Result<void>(std::stop_token)> open;
    std::function<Result<void>(const ShutdownContext&)> close;
};

struct Counter {
    Probe& probe;
    explicit Counter(Probe& control) : probe(control) {
    }
    ~Counter() {
        ++probe.destroyed;
    }
    Result<int> sample(int n, std::stop_token token) {
        ++probe.read;
        if (probe.run)
            return probe.run(n, token);
        return n + 1;
    }
    Result<void> close(const ShutdownContext& context) {
        ++probe.closed;
        if (probe.close)
            return probe.close(context);
        return {};
    }
};

template <class C = Sample> Binding binding() {
    return Binding::bind<C, Counter, &Counter::sample>();
}

inline Provider provider(Probe& probe, std::string_view id = "test.provider",
                         std::string_view instance = "one",
                         std::vector<Binding> bindings = {binding()}) {
    return Provider::define<Counter>(
        id, instance,
        [&](std::stop_token token) -> Result<std::unique_ptr<Counter>> {
            ++probe.made;
            if (probe.open) {
                auto result = probe.open(token);
                if (!result)
                    return std::unexpected{std::move(result).error()};
            }
            return std::make_unique<Counter>(probe);
        },
        std::move(bindings));
}

inline RegistryOptions options(Probe& probe) {
    RegistryOptions config{{Contract::define<Sample>()}, {}, grant};
    config.providers.push_back(provider(probe));
    return config;
}

struct Host {
    Registry* registry;
    std::unique_ptr<Runtime> runtime;
    explicit Host(RegistryOptions config, bool run = true, RuntimeOptions settings = {},
                  Requirement requirement = Requirement::essential) {
        auto made = make_registry(std::move(config));
        check(made.has_value());
        registry = made->get();
        Entries entries;
        entries.push_back({std::move(*made), requirement});
        runtime = create(std::move(entries), settings);
        if (run)
            check(runtime->start() == StartOutcome::running);
    }
    void request() {
        check(runtime->request_stop() == StopRequestOutcome::accepted);
    }
    void stop() {
        request();
        check(runtime->finish_stop().has_value());
    }
    Result<int> call(const Caller& caller = user, Selector selector = {}) {
        return registry->invoke<Sample>(caller, selector, 41);
    }
};

struct Gate {
    std::binary_semaphore entered{0}, resume{0};
    void block() {
        entered.release();
        check(resume.try_acquire_for(10s));
    }
    void wait() {
        check(entered.try_acquire_for(10s));
    }
    void release() {
        resume.release();
    }
};

inline void waiting(const Host& host, std::size_t count) {
    const auto limit = std::chrono::steady_clock::now() + 10s;
    while (host.registry->diagnostics().value().waiting != count) {
        check(std::chrono::steady_clock::now() < limit);
        std::this_thread::yield();
    }
}

template <class T> T joined(std::future<T>& work) {
    check(work.wait_for(10s) == std::future_status::ready);
    return work.get();
}
} // namespace registry_test
