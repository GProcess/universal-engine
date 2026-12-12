#include "check.hpp"

namespace {
using namespace registry_test;

void stop_before_start() {
    Probe probe;
    Host host{options(probe), false};
    check_error(host.call(), Code::invalid_state);
    host.stop();
    check_error(host.call(), Code::invalid_state);
    check(!probe.made);
}

void startup(bool in_factory) {
    Probe probe;
    Gate gate;
    auto config = options(probe);
    config.providers.front().activation = Activation::eager;
    config.providers.front().requirement = Requirement::essential;
    if (in_factory)
        probe.open = [&](auto) {
            gate.block();
            return Result<void>{};
        };
    else
        config.authority = [&](const auto&) {
            gate.block();
            return Decision::allow;
        };
    Host host{std::move(config), false};
    auto start = std::async(std::launch::async, [&] { return host.runtime->start(); });
    gate.wait();
    check_error(host.call(), Code::invalid_state);
    host.request();
    gate.release();
    check(joined(start) == StartOutcome::stopped);
    check(probe.made == int(in_factory) && probe.closed == int(in_factory) && !probe.read);
}

void racing(int stage) {
    Gate gate;
    Probe probe;
    auto config = options(probe);
    if (stage == 0 || stage == 4)
        config.authority = [&](const AccessRequest& r) {
            const bool before_factory = stage == 0 && r.access == Access::activate;
            const bool before_read = stage == 4 && r.access == Access::invoke && probe.made;
            if ((before_factory || before_read) && r.caller == &user)
                gate.block();
            return Decision::allow;
        };
    if (stage == 1)
        probe.open = [&](auto) {
            gate.block();
            return Result<void>{};
        };
    const bool committed = stage == 2 || stage == 3;
    if (committed)
        probe.run = [&](int, std::stop_token token) -> Result<int> {
            gate.block();
            if (stage == 3 && token.stop_requested())
                return failure(Code::cancelled);
            return 42;
        };
    config.limits.operations = 2;
    Host host{std::move(config)};
    auto first = std::async(std::launch::async, [&] { return host.call(); });
    gate.wait();
    auto second = std::async(std::launch::async, [&] { return host.call(other); });
    waiting(host, 1);
    host.request();
    check_error(host.call(), Code::invalid_state);
    check_error(joined(second), Code::cancelled);
    auto finish = std::async(std::launch::async, [&] { return host.runtime->finish_stop(); });
    check(!probe.closed && host.registry->diagnostics()->running == 1);
    gate.release();
    if (stage == 2)
        check(joined(first) == 42);
    else
        check_error(joined(first), Code::cancelled);
    check(joined(finish).has_value());
    check(probe.made == (stage > 0) && probe.read == int(committed) && probe.closed == (stage > 0));
}

void reverse(bool expiry, bool fallback) {
    Probe a, b;
    std::string trace;
    std::optional<std::chrono::steady_clock::time_point> deadline;
    a.close = [&](const ShutdownContext& context) -> Result<void> {
        deadline = context.deadline;
        trace += 'a';
        if (expiry)
            while (std::chrono::steady_clock::now() < *deadline)
                std::this_thread::yield();
        if (!fallback)
            return failure(Code::unsupported);
        return {};
    };
    b.close = [&](const ShutdownContext& context) {
        check(deadline == context.deadline);
        trace += 'b';
        return failure(Code::internal_error);
    };
    auto config = options(a);
    config.providers.push_back(provider(b, "b"));
    {
        Host host{std::move(config), true, {expiry ? 100ms : 5s}};
        check(host.call(user, {"b"}) == 42 && host.call(user, {"test.provider"}) == 42);
        if (!fallback) {
            host.request();
            check_error(host.runtime->finish_stop(), Code::unsupported);
            check_error(host.runtime->finish_stop(), Code::unsupported);
        } else if (expiry) {
            host.request();
            check_error(host.runtime->finish_stop(), Code::timeout);
        }
    }
    check(trace == "ab" && a.destroyed == 1 && b.destroyed == 1);
}
} // namespace

int main() {
    stop_before_start();
    for (bool mode : {false, true}) {
        startup(mode);
        reverse(mode, false);
        reverse(mode, true);
    }
    for (int stage = 0; stage < 5; ++stage)
        racing(stage);
}
