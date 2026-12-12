#include <universal/registry.hpp>

#include <algorithm>
#include <atomic>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <tuple>

namespace universal {
namespace {
using Code = ErrorCode;
using State = ProviderState;
using View = std::string_view;

auto fail(Code code) {
    return std::unexpected{Error{code}};
}

bool valid(View id, bool single = false) {
    if (id.empty() || id.size() > (single ? 63u : 255u))
        return false;
    unsigned segments = 1, length = 0;
    bool underscore = false;
    for (char ch : id) {
        if (ch == '.') {
            if (single || !length || underscore || ++segments > 16)
                return false;
            length = 0;
            continue;
        }
        const bool letter = 'a' <= ch && ch <= 'z';
        if (!letter && (!length || (!(ch >= '0' && ch <= '9') && (ch != '_' || underscore))))
            return false;
        underscore = ch == '_';
        if (++length > 63)
            return false;
    }
    return length && !underscore;
}

bool valid(const std::vector<std::string>& names) {
    if (names.empty())
        return false;
    for (const auto& name : names)
        if (!valid(name) || std::ranges::count(names, name) != 1)
            return false;
    return true;
}

bool covers(const auto& whole, const auto& part) {
    return std::ranges::all_of(
        part, [&](const auto& name) { return std::ranges::find(whole, name) != whole.end(); });
}

template <class F> Result<void> protect(F&& operation, bool& unexpected) noexcept {
    try {
        return operation();
    } catch (const std::bad_alloc&) {
        return fail(Code::resource_exhausted);
    } catch (...) {
        unexpected = true;
        return fail(Code::internal_error);
    }
}

// Retain bounded trusted evidence. Do not copy arbitrary producer text into long-lived state.
void remember(std::optional<Error>& slot, Error&& error) {
    if (slot)
        return;
    if (error.operation().size() > 255 || error.message().size() > 1024)
        slot.emplace(error.code(), error.native_error());
    else
        slot.emplace(std::move(error));
}

} // namespace

std::string Contract::checked_id(View id) {
    return valid(id) ? std::string{id} : std::string{};
}

Provider::Provider(View id, View instance, std::unique_ptr<Storage> storage,
                   std::vector<Binding> bindings)
    : id_(valid(id) ? id : View{}), instance_(valid(instance, true) ? instance : View{}),
      storage_(std::move(storage)), bindings_(std::move(bindings)) {
}

struct Registry::Data {
    struct Row {
        std::size_t contract, provider, binding;
    };
    struct Instance {
        // A release between unlocking and waiting changes the observed value. The same
        // notification handles late stop-callback registration without taking either lock.
        std::atomic<std::uint64_t> generation{};
        void signal() noexcept {
            generation.fetch_add(1);
            generation.notify_all();
        }
        State state{State::inactive};
        bool busy{};
        std::optional<Code> quarantine_code{};
        std::size_t admitted{}, waiting{};
        std::optional<Error> first{}, cleanup{};
    };

    Registry& owner;
    RegistryOptions options;
    std::vector<std::size_t> contract_index;
    std::vector<Row> rows;
    std::size_t types{};
    bool essential{};

    // Fixed topology above. Only the execution owner uses a provider's typed slot.
    std::mutex mutex;
    std::condition_variable drained;
    std::vector<Instance> instances;
    std::vector<Availability> availability;
    std::vector<std::size_t> published;
    std::stop_token token;
    bool started{};
    std::size_t visits{}, admitted{};

    Data(Registry& registry, RegistryOptions config) : owner(registry), options(std::move(config)) {
    }

    const Descriptor& descriptor(const Row& row) const {
        return options.contracts[row.contract].descriptor_;
    }

    Selector target(std::size_t i) const {
        const auto& p = options.providers[i];
        return {p.id_, p.instance_};
    }

    const Contract* lookup(View id) const {
        const auto& contracts = options.contracts;
        const auto it =
            std::ranges::lower_bound(contract_index, id, {}, [&](std::size_t i) -> View {
                return contracts[i].descriptor_.id;
            });
        if (it == contract_index.end() || contracts[*it].descriptor_.id != id)
            return nullptr;
        return &contracts[*it];
    }

    bool validate_contract(const Descriptor& d) const {
        const auto& req = d.requirements;
        if (!valid(d.id) || !valid(req.effects) || !valid(req.permissions) ||
            (req.kind != OperationKind::read && req.kind != OperationKind::write))
            return false;
        for (const auto& member : req.members) {
            if (!valid(member.id) ||
                std::ranges::count(req.members, member.id, &ContractReference::id) != 1)
                return false;
            const auto* c = lookup(member.id);
            if (!c || member.version != c->descriptor_.version)
                return false;
            const auto& child = c->descriptor_.requirements;
            // Direct leaves only. This also excludes every cycle, including self-reference.
            if (!child.members.empty() ||
                (req.kind == OperationKind::read && child.kind != req.kind) ||
                !covers(req.effects, child.effects) || !covers(req.permissions, child.permissions))
                return false;
        }
        return true;
    }

    Result<void> validate() {
        auto& contracts = options.contracts;
        auto& providers = options.providers;
        const auto& l = options.limits;
        constexpr auto max = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
        if (l.bindings > std::vector<Description>{}.max_size() ||
            l.instances > std::vector<ProviderDiagnostics>{}.max_size() ||
            l.contracts > contracts.max_size() || l.instances > instances.max_size() ||
            l.instances > providers.max_size() || l.provider_types > providers.max_size() ||
            l.bindings > rows.max_size() || l.operations > max || l.per_instance > max)
            return fail(Code::invalid_argument);
        if (contracts.size() > l.contracts || providers.size() > l.instances)
            return fail(Code::resource_exhausted);
        std::size_t count = 0;
        for (const auto& p : providers) {
            if (p.bindings_.size() > l.bindings - count)
                return fail(Code::resource_exhausted);
            count += p.bindings_.size();
        }
        contract_index.resize(contracts.size());
        std::iota(contract_index.begin(), contract_index.end(), std::size_t{});
        std::ranges::sort(contract_index, {},
                          [&](std::size_t i) -> View { return contracts[i].descriptor_.id; });
        View previous;
        for (auto index : contract_index) {
            const auto& c = contracts[index];
            if (previous == c.descriptor_.id || !validate_contract(c.descriptor_))
                return fail(Code::invalid_argument);
            previous = c.descriptor_.id;
        }
        instances = std::vector<Instance>(providers.size());
        published.reserve(providers.size());
        rows.reserve(count);
        availability.resize(count, Availability::unknown);
        for (std::size_t i = 0; i < providers.size(); ++i) {
            auto& p = providers[i];
            if (p.id_.empty() || p.instance_.empty() || !p.storage_ || p.bindings_.empty() ||
                (p.activation != Activation::lazy && p.activation != Activation::eager &&
                 p.activation != Activation::disabled) ||
                (p.requirement != ComponentRequirement::optional &&
                 (p.requirement != ComponentRequirement::essential ||
                  p.activation != Activation::eager)))
                return fail(Code::invalid_argument);
            essential |= p.requirement == ComponentRequirement::essential;
            if (p.activation == Activation::disabled)
                instances[i].state = State::disabled;
            bool new_type = true;
            for (std::size_t j = 0; j < i; ++j) {
                if (providers[j].id_ != p.id_)
                    continue;
                new_type = false;
                if (providers[j].instance_ == p.instance_)
                    return fail(Code::invalid_argument);
            }
            if (new_type && ++types > l.provider_types)
                return fail(Code::resource_exhausted);
            for (std::size_t j = 0; j < p.bindings_.size(); ++j) {
                const auto& b = p.bindings_[j];
                const auto* c = lookup(b.ref_.id);
                if (!c || c->type_ != b.contract_ || c->descriptor_.version != b.ref_.version ||
                    p.storage_->type() != b.provider_)
                    return fail(Code::invalid_argument);
                for (const auto& member : c->descriptor_.requirements.members)
                    if (std::ranges::none_of(p.bindings_, [&](const Binding& other) {
                            return other.ref_.id == member.id;
                        }))
                        return fail(Code::invalid_argument);
                rows.push_back({static_cast<std::size_t>(c - contracts.data()), i, j});
            }
        }
        const auto key = [&](const Row& row) {
            const auto& p = providers[row.provider];
            return std::tuple<View, View, View>{descriptor(row).id, p.id_, p.instance_};
        };
        std::ranges::sort(rows, {}, key);
        if (std::ranges::adjacent_find(rows, {}, key) != rows.end())
            return fail(Code::invalid_argument);
        return {};
    }

    bool allow(Access access, const Caller* caller, Selector scope, View id = {},
               const Descriptor* contract = nullptr) const noexcept {
        try {
            return options.authority &&
                   options.authority({access, caller, scope, id, contract}) == Decision::allow;
        } catch (...) {
            return false;
        }
    }

    bool authorize(Access access, const Caller& caller, const Row& row) const {
        const auto& d = descriptor(row);
        const auto scope = target(row.provider);
        const auto check = [&](const Descriptor& item) {
            return (access != Access::inspect || allow(access, &caller, scope, item.id)) &&
                   allow(access, &caller, scope, item.id, &item);
        };
        if (!check(d))
            return false;
        for (const auto& member : d.requirements.members)
            if (!check(lookup(member.id)->descriptor_))
                return false;
        return true;
    }

    Result<const Row*> resolve(const Caller& caller, View id, Selector selector) const {
        if (!valid(id) || (selector.provider && !valid(*selector.provider)) ||
            (selector.instance && (!selector.provider || !valid(*selector.instance, true))))
            return fail(Code::invalid_argument);
        // Decide entitlement even for empty scopes, before touching the binding index.
        if (!allow(selector.instance ? Access::inspect : Access::resolve_scope, &caller, selector,
                   id))
            return fail(Code::permission_denied);
        const auto key = [&](const Row& row) {
            auto scope = target(row.provider);
            return std::tuple<View, View, View>{descriptor(row).id,
                                                selector.provider ? *scope.provider : View{},
                                                selector.instance ? *scope.instance : View{}};
        };
        const auto wanted =
            std::tuple{id, selector.provider.value_or(""), selector.instance.value_or("")};
        auto it = std::ranges::lower_bound(rows, wanted, {}, key);
        if (it == rows.end() || key(*it) != wanted)
            return fail(Code::not_found);
        if (it + 1 != rows.end() && key(*(it + 1)) == wanted)
            return fail(Code::ambiguous);
        if (!authorize(Access::inspect, caller, *it))
            return fail(Code::permission_denied);
        return &*it;
    }

    Description describe(const Row& row) const {
        const auto& p = options.providers[row.provider];
        const auto state = instances[row.provider].state;
        auto status = availability[static_cast<std::size_t>(&row - rows.data())];
        if (state == State::active && status == Availability::unknown)
            status = Availability::available;
        if (state == State::disabled)
            status = Availability::disabled;
        if (state == State::failed || state == State::stopped || state == State::stopping)
            status = Availability::unavailable;
        return {descriptor(row), p.id_, p.instance_, status};
    }

    // Track preflight and metadata separately from quota-bearing calls. No state lock survives
    // an authority call, provider call, wait, or destruction of provider-owned resources.
    struct Visit {
        Data& data;
        bool entered{};
        Instance* reserved{};
        bool exclusive{}, joined_activation{};

        explicit Visit(Data& d) : data(d) {
            std::lock_guard lock{data.mutex};
            if (data.started && data.owner.commit_action()) {
                ++data.visits;
                entered = true;
            }
        }
        ~Visit() {
            if (!entered)
                return;
            std::lock_guard lock{data.mutex};
            if (reserved) {
                --data.admitted;
                --reserved->admitted;
                if (exclusive) {
                    reserved->busy = false;
                    reserved->signal();
                }
            }
            if (!--data.visits)
                data.drained.notify_all();
        }

        Result<void> reserve(Instance& instance) {
            std::lock_guard lock{data.mutex};
            if (!data.owner.commit_action())
                return fail(Code::cancelled);
            if (data.admitted >= data.options.limits.operations ||
                instance.admitted >= data.options.limits.per_instance)
                return fail(Code::resource_exhausted);
            ++data.admitted;
            ++instance.admitted;
            reserved = &instance;
            return {};
        }

        Result<void> acquire() {
            auto& instance = *reserved;
            std::unique_lock lock{data.mutex};
            // Lazy activation is single-shot. Join the pending attempt only while queuing
            // before its outcome is published, even if the initiator still owns the slot later.
            joined_activation = instance.busy && (instance.state == State::inactive ||
                                                  instance.state == State::activating);
            while (instance.busy) {
                const auto observed = instance.generation.load();
                if (!data.owner.commit_action())
                    return fail(Code::cancelled);
                ++instance.waiting;
                lock.unlock();
                {
                    std::stop_callback wake{data.token,
                                            [&instance]() noexcept { instance.signal(); }};
                    instance.generation.wait(observed);
                }
                lock.lock();
                --instance.waiting;
            }
            if (!data.owner.commit_action())
                return fail(Code::cancelled);
            instance.busy = exclusive = true;
            return {};
        }
    };

    Result<void> activate(std::size_t index, bool startup) {
        auto& instance = instances[index];
        auto& p = options.providers[index];
        {
            std::lock_guard lock{mutex};
            if (!owner.commit_action(startup))
                return fail(Code::cancelled);
            instance.state = State::activating;
        }
        bool threw = false;
        auto result = protect([&] { return p.storage_->create(token); }, threw);
        std::lock_guard lock{mutex};
        if (result) {
            published.push_back(index); // Capacity reserved before startup.
            instance.state = State::active;
            return {};
        }
        instance.state = State::failed;
        const auto code = result.error().code();
        remember(instance.first, std::move(result).error());
        return fail(code);
    }
};

Registry::Registry(RegistryOptions options)
    : data_(std::make_unique<Data>(*this, std::move(options))) {
}
Registry::~Registry() = default;

Result<std::unique_ptr<Registry>> make_registry(RegistryOptions options) {
    try {
        std::unique_ptr<Registry> registry{new Registry{std::move(options)}};
        auto status = registry->data_->validate();
        if (!status)
            return std::unexpected{std::move(status).error()};
        return registry;
    } catch (const std::bad_alloc&) {
        return fail(Code::resource_exhausted);
    } catch (const std::length_error&) {
        return fail(Code::resource_exhausted);
    } catch (const std::system_error&) {
        return fail(Code::internal_error);
    }
}

bool Registry::requires_essential() const noexcept {
    return data_->essential;
}

Result<void> Registry::start(std::stop_token token) {
    auto& d = *data_;
    if (!commit_action(true))
        return {};
    d.token = token;
    for (std::size_t i = 0; i < d.instances.size(); ++i) {
        const auto& p = d.options.providers[i];
        if (p.activation != Activation::eager)
            continue;
        if (!commit_action(true))
            break;
        Result<void> result;
        if (d.allow(Access::startup, nullptr, d.target(i))) {
            result = d.activate(i, true);
            if (result)
                continue;
            if (result.error().code() == Code::cancelled && !commit_action(true))
                break;
        } else {
            if (!commit_action(true))
                break;
            std::lock_guard lock{d.mutex};
            d.instances[i].state = State::failed;
            d.instances[i].first.emplace(Code::permission_denied);
            result = fail(Code::permission_denied);
        }
        if (p.requirement == ComponentRequirement::essential) {
            (void)stop(begin_rollback());
            return result;
        }
    }
    std::lock_guard lock{d.mutex};
    d.started = true;
    return {};
}

Result<void> Registry::stop(const ShutdownContext& context) {
    auto& d = *data_;
    std::unique_lock lock{d.mutex};
    d.started = false;
    d.drained.wait(lock, [&] { return !d.visits; });
    Result<void> outcome;
    const auto check_time = [&] {
        if (outcome && std::chrono::steady_clock::now() >= context.deadline)
            outcome = fail(Code::timeout);
    };
    check_time();
    while (!d.published.empty()) {
        const auto index = d.published.back();
        d.published.pop_back();
        auto& instance = d.instances[index];
        instance.state = State::stopping;
        lock.unlock();
        bool threw = false;
        auto closed =
            protect([&] { return d.options.providers[index].storage_->close(context); }, threw);
        lock.lock();
        instance.state = State::stopped;
        if (!closed) {
            if (outcome)
                outcome = fail(closed.error().code());
            remember(instance.cleanup, std::move(closed).error());
        }
        check_time();
    }
    return outcome;
}

Result<void> Registry::dispatch(const Caller& caller, View id, Selector selector,
                                std::type_index type, ContractVersion version, void* frame) {
    auto& d = *data_;
    Data::Visit visit{d};
    if (!visit.entered)
        return fail(Code::invalid_state);
    auto found = d.resolve(caller, id, selector);
    if (!found)
        return std::unexpected{std::move(found).error()};
    const auto& row = **found;
    const auto& contract = d.options.contracts[row.contract];
    if (contract.type_ != type || contract.descriptor_.version != version)
        return fail(Code::invalid_argument);

    auto& p = d.options.providers[row.provider];
    auto& instance = d.instances[row.provider];
    const auto permitted = [&](Access action) { return d.authorize(action, caller, row); };
    if (auto slot = visit.reserve(instance); !slot)
        return slot;
    if (!permitted(Access::invoke))
        return fail(Code::permission_denied);
    if (auto slot = visit.acquire(); !slot)
        return slot;

    // Exclusive until Visit is destroyed. Stop drains visits before touching the slot.
    const auto visible = [&] {
        return (selector.instance || d.allow(Access::resolve_scope, &caller, selector, id)) &&
               permitted(Access::inspect);
    };
    if (!visible() || !permitted(Access::invoke))
        return fail(Code::permission_denied);
    const auto activation_failure = [&](Code code) {
        return fail(permitted(Access::disclose_codes) && !error_code_name(code).empty()
                        ? code
                        : Code::unavailable);
    };
    // A failed state alone cannot distinguish a participant from a fresh caller.
    // Recheck this caller before releasing even the portable cause of a shared failure.
    if (visit.joined_activation && instance.state == State::failed && !instance.quarantine_code)
        return activation_failure(instance.first->code());
    if (instance.state == State::inactive) {
        if (!permitted(Access::activate))
            return fail(Code::permission_denied);
        if (auto result = d.activate(row.provider, false); !result) {
            if (result.error().code() == Code::cancelled && !commit_action())
                return result;
            if (!visible() || !permitted(Access::invoke))
                return fail(Code::permission_denied);
            return activation_failure(result.error().code());
        }
        if (!commit_action())
            return fail(Code::cancelled);
        if (!visible())
            return fail(Code::permission_denied);
    }
    if (instance.state != State::active)
        return fail(Code::unavailable);
    const bool disclose = permitted(Access::disclose_codes);
    if (!permitted(Access::invoke))
        return fail(Code::permission_denied);
    if (!commit_action())
        return fail(Code::cancelled);

    bool threw = false;
    auto result = protect(
        [&] { return p.bindings_[row.binding].dispatch_(p, frame, d.token, disclose); }, threw);
    std::lock_guard lock{d.mutex};
    auto& availability = d.availability[static_cast<std::size_t>(&row - d.rows.data())];
    if (result) {
        availability = Availability::available;
        return {};
    }
    const auto code = result.error().code();
    if (code == Code::unsupported || code == Code::unavailable)
        availability = Availability::unavailable;
    if (threw) {
        instance.state = State::failed;
        instance.quarantine_code = code;
    }
    remember(instance.first, std::move(result).error());
    return fail(disclose && !error_code_name(code).empty() ? code : Code::unavailable);
}

Result<std::vector<Description>> Registry::list(const Caller& caller) const try {
    auto& d = *data_;
    Data::Visit visit{d};
    if (!visit.entered)
        return fail(Code::invalid_state);
    if (!d.allow(Access::discover, &caller, {}))
        return fail(Code::permission_denied);
    std::vector<Description> visible;
    for (const auto& row : d.rows) {
        if (!d.authorize(Access::inspect, caller, row))
            continue;
        std::lock_guard lock{d.mutex};
        visible.push_back(d.describe(row));
    }
    return visible;
} catch (const std::bad_alloc&) {
    return fail(Code::resource_exhausted);
}

Result<Description> Registry::describe(const Caller& caller, View id, Selector selector) const try {
    auto& d = *data_;
    Data::Visit visit{d};
    if (!visit.entered)
        return fail(Code::invalid_state);
    auto found = d.resolve(caller, id, selector);
    if (!found)
        return std::unexpected{std::move(found).error()};
    std::lock_guard lock{d.mutex};
    return d.describe(**found);
} catch (const std::bad_alloc&) {
    return fail(Code::resource_exhausted);
}

Result<RegistryDiagnostics> Registry::diagnostics() const try {
    auto& d = *data_;
    RegistryDiagnostics result;
    result.contracts = d.options.contracts.size();
    result.provider_types = d.types;
    result.providers.reserve(d.instances.size());
    result.bindings.reserve(d.rows.size());
    std::lock_guard lock{d.mutex};
    for (std::size_t i = 0; i < d.instances.size(); ++i) {
        const auto& p = d.options.providers[i];
        const auto& s = d.instances[i];
        const auto running = s.admitted - s.waiting;
        result.running += running;
        result.waiting += s.waiting;
        result.providers.push_back({p.id_, p.instance_, p.activation, p.requirement, s.state,
                                    running, s.waiting, s.first, s.cleanup,
                                    s.quarantine_code.has_value(), s.quarantine_code});
    }
    for (const auto& row : d.rows)
        result.bindings.push_back(d.describe(row));
    return result;
} catch (const std::bad_alloc&) {
    return fail(Code::resource_exhausted);
}

} // namespace universal
