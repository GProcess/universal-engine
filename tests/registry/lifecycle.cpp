#include "check.hpp"

#include <stdexcept>

namespace {
using namespace registry_test;

void policies() {
    for (auto policy : {Activation::eager, Activation::lazy, Activation::disabled})
        for (auto need : {Requirement::essential, Requirement::optional})
            for (auto component : {Requirement::essential, Requirement::optional}) {
                Probe probe;
                auto config = options(probe);
                auto& p = config.providers.front();
                p.activation = policy;
                p.requirement = need;
                auto made = make_registry(std::move(config));
                if (need == Requirement::essential && policy != Activation::eager) {
                    check_error(made, Code::invalid_argument);
                    continue;
                }
                check(made.has_value());
                auto& registry = **made;
                Entries entries;
                int hooks = 0;
                add(entries, [&](auto) {
                    ++hooks;
                    return Result<void>{};
                });
                entries.push_back({std::move(*made)});
                entries.back().requirement = component;
                auto runtime = make_runtime({}, std::move(entries));
                if (need == Requirement::essential && component == Requirement::optional) {
                    check_error(runtime, Code::invalid_argument);
                    check(!hooks && !probe.made);
                    continue;
                }
                check(runtime && (*runtime)->start() == StartOutcome::running);
                check(hooks == 1 && probe.made == (policy == Activation::eager) && !probe.read);
                auto seen = registry.describe(user, Sample::id);
                check(seen && seen->availability ==
                                  (policy == Activation::disabled ? Availability::disabled
                                   : policy == Activation::lazy   ? Availability::unknown
                                                                  : Availability::available));
                auto value = registry.invoke<Sample>(user);
                if (policy == Activation::disabled)
                    check_error(value, Code::unavailable);
                else
                    check(value == 1);
            }
}

void startup() {
    for (bool denied : {false, true})
        for (auto need : {Requirement::essential, Requirement::optional}) {
            Probe a, b, c;
            std::string trace;
            a.close = [&](auto&) {
                trace += 'a';
                return failure(Code::internal_error);
            };
            b.close = [&](auto&) {
                trace += 'b';
                return failure(Code::unavailable);
            };
            c.open = [](auto) { return failure(Code::unsupported); };
            auto config = options(a);
            config.providers.push_back(provider(b, "b"));
            config.providers.push_back(provider(c, "c"));
            for (auto& p : config.providers)
                p.activation = Activation::eager;
            config.providers.back().requirement = need;
            config.authority = [&](const AccessRequest& r) {
                if (r.access == Access::startup) {
                    check(!r.caller);
                    if (denied && r.target.provider == "c")
                        return Decision::deny;
                }
                return Decision::allow;
            };
            Host host{std::move(config), false};
            auto result = host.runtime->start();
            const auto expected = denied ? Code::permission_denied : Code::unsupported;
            if (need == Requirement::essential) {
                check_error(result, expected);
                check_error(host.runtime->finish_stop(), expected);
                check(!host.runtime->snapshot().stop_requested);
            } else {
                check(result == StartOutcome::running);
                check_error(host.call(user, {"c"}), Code::unavailable);
                host.request();
                check_error(host.runtime->finish_stop(), Code::unavailable);
            }
            check(trace == "ba" && a.destroyed == 1 && b.destroyed == 1 && c.made == !denied);
            const auto status = host.registry->diagnostics();
            check(status && status->providers[2].first_failure->code() == expected);
            check(status->providers[0].cleanup_failure->code() == Code::internal_error);
        }
    Probe probe;
    probe.open = [](auto) { return failure(Code::unsupported); };
    auto config = options(probe);
    config.providers.front().activation = Activation::eager;
    Host host{std::move(config)};
    check(host.registry->list(user)->front().availability == Availability::unavailable);
    check_error(host.call(), Code::unavailable);
    host.stop();
    check(probe.made == 1 && !probe.closed);
}

void quarantine_after_failure() {
    Probe probe;
    probe.run = [&](int, std::stop_token) -> Result<int> {
        if (probe.read == 1) {
            Error error{Code::unsupported};
            check(error.try_set_operation("sample"));
            return std::unexpected{std::move(error)};
        }
        throw std::runtime_error{"private exception"};
    };
    probe.close = [](const auto&) { return failure(Code::timeout); };
    Host host{options(probe)};
    check_error(host.call(), Code::unsupported);
    const auto degraded = host.registry->diagnostics();
    check(degraded && !degraded->providers[0].quarantine_code);
    const auto fault = host.call();
    check_error(fault, Code::internal_error);
    check(fault.error().message().empty() && fault.error().operation().empty() &&
          !fault.error().native_error());
    check_error(host.call(), Code::unavailable);
    check(probe.read == 2);
    host.request();
    check_error(host.runtime->finish_stop(), Code::timeout);
    check(probe.closed == 1 && probe.destroyed == 1);
    const auto status = host.registry->diagnostics();
    check(status && !status->waiting && !status->running);
    const auto& provider = status->providers.front();
    check(provider.quarantined && provider.first_failure &&
          provider.first_failure->code() == Code::unsupported &&
          provider.first_failure->operation() == "sample");
    check(provider.cleanup_failure && provider.cleanup_failure->code() == Code::timeout);
    check(provider.quarantine_code == Code::internal_error);
}

void faults() {
    Probe probe;
    for (int mode = 0; mode < 4; ++mode) {
        auto config = options(probe);
        if (mode == 0)
            config.authority = {};
        else
            config.authority = [mode](const AccessRequest& r) {
                if (mode == 1)
                    return Decision::uncertain;
                if (mode == 2)
                    throw 1;
                return r.access == Access::activate ? Decision::deny : Decision::allow;
            };
        Host host{std::move(config)};
        check_error(host.call(), Code::permission_denied);
        check(!probe.made &&
              host.registry->diagnostics()->providers.front().state == ProviderState::inactive);
    }

    auto missing = options(probe);
    missing.providers.front() = Provider::define<Counter>("a", "a", {}, {binding()});
    check_error(make_registry(std::move(missing)), Code::invalid_argument);
    for (int mode = 0; mode < 3; ++mode) {
        auto config = options(probe);
        config.providers.front() =
            Provider::define<Counter>("a", "a",
                                      [mode](auto) -> Result<std::unique_ptr<Counter>> {
                                          if (mode == 1)
                                              throw std::bad_alloc{};
                                          if (mode == 2)
                                              throw 1;
                                          return nullptr;
                                      },
                                      {binding()});
        Host host{std::move(config)};
        check_error(host.call(), mode == 1 ? Code::resource_exhausted : Code::internal_error);
        check_error(host.call(), Code::unavailable);
        check(!host.registry->diagnostics()->running);
    }
    probe.run = [&](int, std::stop_token) -> Result<int> {
        if (probe.read == 1)
            throw std::bad_alloc{};
        return 42;
    };
    probe.close = [](auto&) -> Result<void> { throw 1; };
    Host host{options(probe)};
    check_error(host.call(), Code::resource_exhausted);
    check(host.call() == 42);
    host.request();
    check_error(host.runtime->finish_stop(), Code::internal_error);
    check(probe.destroyed == 1);
}

} // namespace
int main() {
    policies();
    startup();
    quarantine_after_failure();
    faults();
}
