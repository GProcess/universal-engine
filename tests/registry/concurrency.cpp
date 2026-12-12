#include "check.hpp"

namespace {
using namespace registry_test;

void contenders(bool fail, bool quarantine) {
    Probe probe;
    Gate gate;
    std::atomic<int> active{};
    probe.open = [&](auto) -> Result<void> {
        if (!quarantine)
            gate.block();
        if (fail)
            return failure(Code::unavailable);
        return {};
    };
    probe.run = [&](int, std::stop_token) -> Result<int> {
        if (++active != 1)
            throw 2;
        if (quarantine) {
            gate.block();
            throw 1;
        }
        std::this_thread::yield();
        --active;
        return 42;
    };
    Host host{options(probe)};
    auto call = [&] { return host.call(); };
    auto first = std::async(std::launch::async, call);
    gate.wait();
    std::vector<std::future<Result<int>>> work;
    for (int i = 0; i < 15; ++i)
        work.push_back(std::async(std::launch::async, call));
    waiting(host, work.size());
    gate.release();
    if (fail || quarantine)
        check_error(joined(first), fail ? Code::unavailable : Code::internal_error);
    else
        check(joined(first) == 42);
    for (auto& f : work) {
        if (fail || quarantine)
            check_error(joined(f), Code::unavailable);
        else
            check(joined(f) == 42);
    }
    if (fail || quarantine)
        check_error(call(), Code::unavailable);
    const auto status = host.registry->diagnostics();
    check(status && !status->waiting && !status->running &&
          status->providers[0].quarantined == quarantine);
    check(probe.made == 1 && probe.read == (fail ? 0 : quarantine ? 1 : 16));
    host.stop();
    check(probe.closed == !fail);
}

void revoke(bool activation) {
    Gate gate;
    Probe probe;
    std::atomic<bool> revoked{};
    if (activation)
        probe.open = [&](auto) {
            gate.block();
            return Result<void>{};
        };
    else
        probe.run = [&](int, std::stop_token) {
            if (probe.read == 1)
                gate.block();
            return 42;
        };
    auto config = options(probe);
    config.authority = [&](const AccessRequest& r) {
        return r.access == Access::invoke && r.caller == &user && revoked ? Decision::deny
                                                                          : Decision::allow;
    };
    Host host{std::move(config)};
    auto first =
        std::async(std::launch::async, [&] { return host.call(activation ? user : other); });
    gate.wait();
    auto second =
        std::async(std::launch::async, [&] { return host.call(activation ? other : user); });
    waiting(host, 1);
    revoked = true;
    gate.release();
    check_error(joined(activation ? first : second), Code::permission_denied);
    check(joined(activation ? second : first) == 42);
    check(probe.made == 1 && probe.read == 1);
    check(host.call(other) == 42);
}

void deny_before_factory() {
    Probe probe;
    Gate gate;
    auto config = options(probe);
    config.authority = [&](const AccessRequest& request) {
        if (request.access == Access::activate && request.caller == &user) {
            gate.block();
            return Decision::deny;
        }
        return Decision::allow;
    };
    Host host{std::move(config)};
    auto denied = std::async(std::launch::async, [&] { return host.call(); });
    gate.wait();
    auto allowed = std::async(std::launch::async, [&] { return host.call(other); });
    waiting(host, 1);
    check(!probe.made);
    gate.release();
    check_error(joined(denied), Code::permission_denied);
    check(joined(allowed) == 42 && probe.made == 1 && probe.read == 1);
    check(!host.registry->diagnostics()->providers[0].first_failure);
}

void quotas(bool global) {
    Probe a, b;
    Gate gate;
    std::atomic<int> block{1};
    a.run = [&](int, std::stop_token) {
        if (block.exchange(0))
            gate.block();
        return 42;
    };
    auto config = options(a);
    config.providers.push_back(provider(b, "b"));
    if (global)
        config.limits.operations = 2;
    else
        config.limits.per_instance = 2;
    Host host{std::move(config)};
    auto call = [&] { return host.call(user, {"test.provider"}); };
    for (int round = 0; round < 2; ++round) {
        block = 1;
        auto first = std::async(std::launch::async, call);
        gate.wait();
        auto second = std::async(std::launch::async, call);
        waiting(host, 1);
        check_error(call(), Code::resource_exhausted);
        auto sibling = host.call(user, {"b"});
        if (global)
            check_error(sibling, Code::resource_exhausted);
        else
            check(sibling == 42);
        check(host.registry->list(user)->size() == 2);
        check(host.registry->describe(user, Sample::id, {"test.provider"})->availability ==
              Availability::available);
        gate.release();
        check(joined(first) == 42 && joined(second) == 42);
        check(host.call(user, {"b"}) == 42);
        auto status = host.registry->diagnostics();
        check(status && !status->running && !status->waiting);
    }
}
} // namespace

int main() {
    deny_before_factory();
    contenders(false, false);
    contenders(true, false);
    contenders(false, true);
    for (bool mode : {false, true}) {
        revoke(mode);
        quotas(mode);
    }
}
