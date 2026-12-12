#include "check.hpp"

#include <limits>

namespace {
using namespace registry_test;
constexpr auto invalid = Code::invalid_argument;

struct Dynamic : Sample {
    static inline std::string_view id;
    static inline Requirements spec = Sample::requirements();
    static Requirements requirements() {
        return spec;
    }
};
struct ThrowingMove {
    ThrowingMove(ThrowingMove&&) noexcept(false);
};
struct ThrowingContract : Sample {
    using Output = ThrowingMove;
    static Output project(Output&&, bool);
};
struct FallibleProjection : Sample {
    static Result<int> project(int&&, bool);
};
static_assert(!std::is_nothrow_move_constructible_v<Result<ThrowingMove>>);
static_assert(RegistryContract<Sample>);
static_assert(!RegistryContract<ThrowingContract>);
static_assert(!RegistryContract<FallibleProjection>);

struct Forged : Sample {
    using Output = std::string;
    static Output project(Output&& value, bool) {
        return std::move(value);
    }
    static Requirements requirements() {
        return {OperationKind::write, {"erase"}, {"admin"}};
    }
};
struct Alias : Sample {};
struct Old : Sample {
    static constexpr ContractVersion version{1, 2, 2};
};

void identifiers() {
    Probe probe;
    const auto test = [&](const std::string& id, bool ok) {
        Dynamic::id = id;
        for (int field : {0, 1, 2}) {
            RegistryOptions config{{Contract::define<Sample>()}, {}, grant};
            if (field == 0) {
                config.contracts = {Contract::define<Dynamic>()};
                config.providers.push_back(provider(probe, "test", "a", {binding<Dynamic>()}));
            } else
                config.providers.push_back(
                    provider(probe, field == 1 ? id : "test", field == 2 ? id : "a"));
            auto made = make_registry(std::move(config));
            if (ok && (field != 2 || (id.size() <= 63 && id.find('.') == std::string::npos)))
                check(made.has_value());
            else
                check_error(made, invalid);
        }
    };
    for (auto id : {"", "a.", ".a", "a..a", "a.5", "9", "a-b", "a__b", "a_", "a._b", "_a", "X",
                    "a.*", "a ", "a\xc3\xa9"})
        test(id, false);
    test(std::string("a\0b", 3), false);
    test("a_09_x2", true);
    const std::string part(63, 'b');
    test(part, true);
    test(part + "a", false);
    std::string many = "a";
    for (int i = 1; i < 16; ++i)
        many += ".a";
    test(many, true);
    test(many + ".b", false);
    test(part + "." + part + "." + part + "." + part, true);
    test(part + "." + part + "." + part + "." + std::string(62, 'b') + ".c", false);
    check(!probe.made);
}

void contracts() {
    Probe probe;
    Host empty{{{}, {}, grant}};
    check(empty.registry->list(user)->empty());
    Host only{{{Contract::define<Sample>()}, {}, grant}};
    check_error(only.call(), Code::not_found);
    check(only.registry->diagnostics()->contracts == 1);

    const auto reject = [&](std::vector<Contract> contracts, std::vector<Binding> bindings) {
        RegistryOptions config{std::move(contracts), {}, grant};
        config.providers.push_back(provider(probe, "test", "one", std::move(bindings)));
        check_error(make_registry(std::move(config)), invalid);
    };
    auto sample = Contract::define<Sample>();
    reject({sample, sample}, {binding()});
    reject({sample}, {binding(), binding()});
    reject({sample}, {binding<Alias>()});
    reject({sample}, {binding<Old>()});
    reject({Contract::define<Forged>()}, {binding()});
    reject({}, {binding()});
    auto wrong_slot = options(probe);
    wrong_slot.providers.front() = Provider::define<int>(
        "test", "one", [](auto) { return std::make_unique<int>(); }, {binding()});
    check_error(make_registry(std::move(wrong_slot)), invalid);
    auto duplicate = options(probe);
    duplicate.providers.push_back(provider(probe));
    check_error(make_registry(std::move(duplicate)), invalid);

    Dynamic::id = "test.all";
    const ContractReference ref{std::string{Sample::id}, Sample::version};
    const auto aggregate = [&](std::vector<ContractReference> members) {
        Dynamic::spec = Sample::requirements();
        Dynamic::spec.members = std::move(members);
        return Contract::define<Dynamic>();
    };
    for (auto bad :
         {aggregate({ref, ref}), aggregate({{"test.all", Sample::version}}),
          aggregate({{"missing", Sample::version}}), aggregate({{"test.sample", Old::version}})})
        reject({sample, bad}, {binding(), binding<Dynamic>()});
    reject({sample, aggregate({ref})}, {binding<Dynamic>()});
    auto child = aggregate({ref});
    Dynamic::id = "parent";
    auto parent = aggregate({{"test.all", Sample::version}});
    check_error(make_registry({{sample, child, parent}, {}, grant}), invalid);
    Dynamic::id = "test.all";
    check_error(make_registry({{parent, aggregate({{"parent", Sample::version}})}, {}, grant}),
                invalid);
    for (int bad = 0; bad < 4; ++bad) {
        Dynamic::spec = Sample::requirements();
        Dynamic::spec.members = {ref};
        auto& names = bad < 2 ? Dynamic::spec.effects : Dynamic::spec.permissions;
        if (bad % 2)
            names = {"another"};
        else
            names.push_back(names.front());
        reject({sample, Contract::define<Dynamic>()}, {binding(), binding<Dynamic>()});
    }
    check(!probe.made);
    Host host{options(probe)};
    check_error(host.registry->invoke<Forged>(user), invalid);
    check_error(host.registry->invoke<Alias>(user), invalid);
    check_error(host.registry->invoke<Old>(user), invalid);
    check_error(host.call(user, {{}, "one"}), invalid);
    check_error(host.call(user, {"test", "a.b"}), invalid);
    check_error(host.registry->describe(user, "A"), invalid);
    check(!probe.made);
}

void limits() {
    Probe probe;
    for (auto field :
         {&RegistryLimits::contracts, &RegistryLimits::provider_types, &RegistryLimits::instances,
          &RegistryLimits::bindings, &RegistryLimits::operations, &RegistryLimits::per_instance}) {
        auto config = options(probe);
        config.limits.*field = std::numeric_limits<std::size_t>::max();
        check_error(make_registry(std::move(config)), invalid);
        config = options(probe);
        config.limits.*field = 0;
        if (field == &RegistryLimits::operations || field == &RegistryLimits::per_instance) {
            Host host{std::move(config)};
            check_error(host.call(), Code::resource_exhausted);
        } else
            check_error(make_registry(std::move(config)), Code::resource_exhausted);
    }
    check(!probe.made);
}

void resolution() {
    for (bool sibling : {false, true}) {
        Probe probe;
        auto config = options(probe);
        if (sibling) {
            config.providers.push_back(provider(probe, "test.provider", "hidden"));
            config.providers.back().activation = Activation::disabled;
        }
        config.authority = [](const AccessRequest& r) {
            if (r.caller == &user &&
                (r.access == Access::resolve_scope || r.target.instance == "hidden"))
                return Decision::deny;
            return Decision::allow;
        };
        Host host{std::move(config)};
        check(host.registry->list(user)->size() == 1);
        for (auto selector : {Selector{}, Selector{"test.provider"}}) {
            check_error(host.call(user, selector), Code::permission_denied);
            check_error(host.registry->describe(user, Sample::id, selector),
                        Code::permission_denied);
            if (sibling)
                check_error(host.call(other, selector), Code::ambiguous);
            else
                check(host.call(other, selector) == 42);
        }
        check_error(host.call(user, {"test.provider", "hidden"}), Code::permission_denied);
        check_error(host.call(other, {"test.provider", "hidden"}),
                    sibling ? Code::unavailable : Code::not_found);
        check(host.call(user, {"test.provider", "one"}) == 42);
        check(probe.made == 1);
    }
    Probe first, second;
    first.open = [](auto) { return failure(Code::unsupported); };
    auto config = options(first);
    config.providers.push_back(provider(second, "second"));
    Host host{std::move(config)};
    check_error(host.call(user, {"test.provider"}), Code::unsupported);
    check_error(host.call(), Code::ambiguous);
    check_error(host.call(user, {"test.provider"}), Code::unavailable);
    check(first.made == 1 && !second.made);
    check(host.call(user, {"second"}) == 42);
}

} // namespace

int main() {
    identifiers();
    contracts();
    limits();
    resolution();
}
