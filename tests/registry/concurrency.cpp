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
        if (fail) {
            Error error{Code::unsupported, NativeError{NativeErrorDomain::posix_errno, 42}};
            check(error.try_set_message("private") && error.try_set_operation("open"));
            return std::unexpected{std::move(error)};
        }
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
    const auto check_result = [&](const Result<int>& result, bool initiator) {
        if (fail) {
            check_error(result, Code::unsupported);
            check(!result.error().native_error() && result.error().message().empty() &&
                  result.error().operation().empty());
        } else if (quarantine) {
            check_error(result, initiator ? Code::internal_error : Code::unavailable);
        } else {
            check(result == 42);
        }
    };
    check_result(joined(first), true);
    for (auto& f : work)
        check_result(joined(f), false);
    if (fail || quarantine)
        check_error(call(), Code::unavailable);
    const auto status = host.registry->diagnostics();
    check(status && !status->waiting && !status->running &&
          status->providers[0].quarantined == quarantine);
    check(probe.made == 1 && probe.read == (fail ? 0 : quarantine ? 1 : 16));
    host.stop();
    check(probe.closed == !fail);
}

struct Aggregate : Sample {
    static constexpr std::string_view id = "test.aggregate";
    static Requirements requirements() {
        auto result = Sample::requirements();
        result.members.push_back({std::string{Sample::id}, Sample::version});
        return result;
    }
};

void restricted_waiters() {
    Probe probe;
    Gate gate, disclosure;
    probe.open = [&](auto) {
        gate.block();
        return failure(Code::unsupported);
    };
    const Caller restricted{}, revoked{}, hidden{};
    std::atomic<bool> revoke_member{};
    auto config = options(probe);
    config.contracts.push_back(Contract::define<Aggregate>());
    config.providers.front() =
        provider(probe, "test.provider", "one", {binding(), binding<Aggregate>()});
    config.authority = [&](const AccessRequest& request) {
        if (request.caller == &user && request.access == Access::disclose_codes)
            disclosure.block();
        if (request.capability == Sample::id) {
            if (request.caller == &hidden && request.access == Access::inspect && revoke_member)
                return Decision::deny;
            if (request.caller == &restricted && request.access == Access::disclose_codes)
                return Decision::deny;
            if (request.caller == &revoked && request.access == Access::invoke && revoke_member)
                return Decision::deny;
        }
        return Decision::allow;
    };
    Host host{std::move(config)};
    const auto call = [&](const Caller& caller) {
        return host.registry->invoke<Aggregate>(caller, {"test.provider", "one"});
    };
    auto first = std::async(std::launch::async, [&] { return host.call(); });
    gate.wait();
    auto allowed = std::async(std::launch::async, [&] { return call(other); });
    auto filtered = std::async(std::launch::async, [&] { return call(restricted); });
    auto denied = std::async(std::launch::async, [&] { return call(revoked); });
    auto concealed = std::async(std::launch::async, [&] { return call(hidden); });
    waiting(host, 4);
    revoke_member = true;
    gate.release();

    // The failure is published, but the initiating caller still holds the execution slot.
    disclosure.wait();
    auto late = std::async(std::launch::async, [&] { return call(other); });
    waiting(host, 5);
    disclosure.release();
    check_error(joined(first), Code::unsupported);
    check_error(joined(allowed), Code::unsupported);
    check_error(joined(filtered), Code::unavailable);
    check_error(joined(denied), Code::permission_denied);
    check_error(joined(concealed), Code::permission_denied);
    check_error(joined(late), Code::unavailable);
    check_error(call(other), Code::unavailable);
    const auto status = host.registry->diagnostics();
    check(status && !status->waiting && !status->running && probe.made == 1 && !probe.read);
    host.stop();
    check(!probe.closed);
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
    restricted_waiters();
    deny_before_factory();
    contenders(false, false);
    contenders(true, false);
    contenders(false, true);
    for (bool mode : {false, true}) {
        revoke(mode);
        quotas(mode);
    }
}
