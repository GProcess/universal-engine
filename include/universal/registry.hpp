#pragma once

#include <universal/runtime.hpp>

#include <concepts>
#include <functional>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <utility>

namespace universal {

/// Exact contract version. All three components participate in matching.
struct ContractVersion {
    std::uint32_t major, minor, patch;
    bool operator==(const ContractVersion&) const = default;
};

/// Owned identity and required version of one direct member.
struct ContractReference {
    std::string id;
    ContractVersion version;
};

/// Declared effect class. A read cannot compose writes.
enum class OperationKind { read, write };

/// Owned, unique effect and permission lists must cover every direct member.
/// Members must resolve to distinct leaves bound on the same instance.
struct Requirements {
    OperationKind kind;
    std::vector<std::string> effects;
    std::vector<std::string> permissions;
    std::vector<ContractReference> members{};
};

/// Fixed contract metadata for policy review. Carries neither grants nor live state.
struct Descriptor {
    std::string id;
    ContractVersion version;
    std::type_index input;
    std::type_index output;
    Requirements requirements;
};

/// Projection must produce the declared value directly. Only the provider can return an error.
/// The final move out of the dispatch frame must not throw after the operation has committed.
template <class C>
concept RegistryContract = std::is_nothrow_move_constructible_v<Result<typename C::Output>> &&
                           requires(typename C::Output&& value, bool disclose) {
                               {
                                   C::project(std::move(value), disclose)
                               } -> std::same_as<typename C::Output>;
                           };

/// Domain code defines each contract once. Only the matching C++ type can invoke it.
class Contract {
  public:
    /// Copy C metadata and capture type identity. Assembly may throw before validation.
    template <RegistryContract C> static Contract define() {
        return Contract{typeid(Contract::Tag<C>),
                        {checked_id(C::id), C::version, typeid(typename C::Input),
                         typeid(typename C::Output), C::requirements()}};
    }

  private:
    friend class Binding;
    friend class Registry;
    template <class> struct Tag {};
    static std::string checked_id(std::string_view id);
    Contract(std::type_index type, Descriptor descriptor)
        : type_(type), descriptor_(std::move(descriptor)) {
    }
    std::type_index type_;
    Descriptor descriptor_;
};

/// Use for a contract with no request payload.
struct NoInput {};

/// Opt in only for owned successes that contain no private diagnostics.
template <class T> struct PublicOutput {
    using Output = T;
    /// Transfer the owned payload regardless of code disclosure permission.
    static T project(T&& value, bool) {
        return std::move(value);
    }
};

/// Views are borrowed for a single call. An instance requires a provider.
struct Selector {
    std::optional<std::string_view> provider{};
    std::optional<std::string_view> instance{};
};

/// Lazy waits for authorized demand, eager runs at startup, disabled never runs.
enum class Activation { lazy, eager, disabled };
/// Instance lifecycle. Failed can also indicate a quarantined acquisition.
enum class ProviderState { disabled, inactive, activating, active, failed, stopping, stopped };
/// Per-binding observation. An unavailable read can recover on a later call.
enum class Availability { unknown, available, unavailable, disabled };

/// The host establishes identity by binding its own context object to a request.
struct Caller {};

/// Distinct checks. resolve_scope requires visibility of the entire requested scope.
enum class Access { discover, resolve_scope, inspect, startup, activate, invoke, disclose_codes };
/// Only allow grants access. Uncertainty fails closed.
enum class Decision { deny, allow, uncertain };

/// A scope or exact visibility check has no descriptor. Startup has no caller or capability.
/// All references expire on return. The authority must be safe for concurrent calls.
struct AccessRequest {
    Access access;
    const Caller* caller;
    Selector target;
    std::string_view capability;
    const Descriptor* contract;
};

/// Trusted, bounded host policy. Check each effect. Never reenter or wait on dispatch.
/// Missing or throwing policy denies access. Keep captured state alive through all calls.
using Authority = std::function<Decision(const AccessRequest&)>;

class Provider;

/// Associate a contract with a trusted member function at composition time.
class Binding {
  public:
    /// Bind a non-null P member returning Result<C::Output>. The optional stop token
    /// allows cooperation after commit. Never retain borrowed inputs or expose the instance.
    template <RegistryContract C, class P, auto Method> static Binding bind();

  private:
    friend class Registry;
    template <class C> struct Frame {
        const typename C::Input& input;
        std::optional<Result<typename C::Output>> result;
    };
    using Dispatch = Result<void>(Provider&, void*, std::stop_token, bool);
    Binding(ContractReference ref, std::type_index contract, std::type_index provider,
            Dispatch* dispatch)
        : ref_(std::move(ref)), contract_(contract), provider_(provider), dispatch_(dispatch) {
    }
    ContractReference ref_;
    std::type_index contract_, provider_;
    Dispatch* dispatch_;
};

/// Move-only definition. The typed slot exists before startup. A successful factory transfers
/// exclusive ownership. A provider may implement Result<void> close(const ShutdownContext&).
class Provider {
  public:
    /// On error undo partial work. On success transfer a non-null, fully initialized P.
    /// Destruction must be safe and nonthrowing even after a failed, quiescent close.
    template <class P> using Factory = std::function<Result<std::unique_ptr<P>>(std::stop_token)>;
    /// Copy both key parts and take the factory and bindings. Assembly may allocate.
    /// Keep captures valid until release. Only eager providers may be essential.
    template <class P>
    static Provider define(std::string_view id, std::string_view instance, Factory<P> factory,
                           std::vector<Binding> bindings) {
        return Provider{id, instance,
                        factory ? std::make_unique<Slot<P>>(std::move(factory)) : nullptr,
                        std::move(bindings)};
    }

    Activation activation{Activation::lazy};
    ComponentRequirement requirement{ComponentRequirement::optional};

  private:
    friend class Binding;
    friend class Registry;
    struct Storage {
        virtual ~Storage() = default;
        virtual std::type_index type() const = 0;
        virtual Result<void> create(std::stop_token) = 0;
        virtual Result<void> close(const ShutdownContext&) = 0;
    };

    template <class P> struct Slot final : Storage {
        explicit Slot(Factory<P> factory) : factory_(std::move(factory)) {
        }
        std::type_index type() const override {
            return typeid(Slot<P>);
        }
        Result<void> create(std::stop_token token) override {
            auto made = factory_(token);
            if (!made)
                return std::unexpected{std::move(made).error()};
            if (!*made)
                return std::unexpected{Error{ErrorCode::internal_error}};
            value_ = std::move(*made);
            return {};
        }
        Result<void> close(const ShutdownContext& context) override {
            auto owned = std::move(value_);
            if constexpr (requires { owned->close(context); }) {
                return owned->close(context);
            } else {
                return {};
            }
        }
        Factory<P> factory_;
        std::unique_ptr<P> value_;
    };
    Provider(std::string_view id, std::string_view instance, std::unique_ptr<Storage> storage,
             std::vector<Binding> bindings);
    std::string id_, instance_;
    std::unique_ptr<Storage> storage_;
    std::vector<Binding> bindings_;
};

template <RegistryContract C, class P, auto Method> Binding Binding::bind() {
    static_assert(std::is_member_function_pointer_v<decltype(Method)> && Method != nullptr);
    // Both concrete types are verified before dispatch. The caller owns the stack frame.
    return {{Contract::checked_id(C::id), C::version},
            typeid(Contract::Tag<C>),
            typeid(Provider::Slot<P>),
            [](Provider& provider, void* opaque, [[maybe_unused]] std::stop_token token,
               bool disclose) -> Result<void> {
                auto& slot = static_cast<Provider::Slot<P>&>(*provider.storage_);
                auto& frame = *static_cast<Frame<C>*>(opaque);
                auto result = [&]() {
                    if constexpr (std::is_invocable_v<decltype(Method), P&,
                                                      const typename C::Input&, std::stop_token>)
                        return std::invoke(Method, *slot.value_, frame.input, token);
                    else if constexpr (std::is_same_v<typename C::Input, NoInput>)
                        return std::invoke(Method, *slot.value_);
                    else
                        return std::invoke(Method, *slot.value_, frame.input);
                }();
                static_assert(std::is_same_v<decltype(result), Result<typename C::Output>>);
                if (!result)
                    return std::unexpected{std::move(result).error()};
                frame.result.emplace(std::in_place, C::project(std::move(*result), disclose));
                return {};
            }};
}

/// Fixed construction and concurrent invocation ceilings. Both operation limits count
/// waiters. Zero permits none. Bound preflight and host threads separately.
struct RegistryLimits {
    std::size_t contracts{4096}, provider_types{256}, instances{1024}, bindings{16384};
    std::size_t operations{256}, per_instance{64};
};

/// Transfer a complete host composition. Only lifecycle and availability change later.
struct RegistryOptions {
    std::vector<Contract> contracts;
    std::vector<Provider> providers;
    Authority authority;
    RegistryLimits limits{};
};

/// Owned observation of a visible binding. Grants no subsequent access.
struct Description {
    Descriptor contract;
    std::string provider, instance;
    Availability availability;
};

/// Trusted instance snapshot. Running includes reserved work outside the queue.
struct ProviderDiagnostics {
    std::string provider, instance;
    Activation activation;
    ComponentRequirement requirement;
    ProviderState state;
    std::size_t running{}, waiting{};
    std::optional<Error> first_failure{};   ///< First activation or invocation failure.
    std::optional<Error> cleanup_failure{}; ///< Independent failure during release.
    bool quarantined{};
    /// Present exactly when quarantined, even after an earlier ordinary failure or cleanup.
    std::optional<ErrorCode> quarantine_code{};
};

/// Unfiltered owned counts and snapshots. Restrict identities and errors to trusted hosts.
struct RegistryDiagnostics {
    std::size_t contracts{}, provider_types{}, running{}, waiting{};
    std::vector<ProviderDiagnostics> providers;
    std::vector<Description> bindings;
};

/// Transfer ownership to make_runtime. Borrow only until Runtime destruction and join all users
/// before destruction. Consumer operations are synchronous and require a running Runtime.
/// Concurrent consumers are allowed. Keep caller, input and views stable during each call.
/// Invalid lifecycle returns invalid_state. Copy allocation failure gives resource_exhausted.
class Registry final : public RuntimeComponent {
  public:
    ~Registry() override;
    /// True when an essential provider precludes an optional runtime entry.
    bool requires_essential() const noexcept override;
    /// List permitted bindings without activation. Rows can reflect different instants.
    /// Discovery denial returns permission_denied. Hidden members hide the aggregate.
    [[nodiscard]] Result<std::vector<Description>> list(const Caller& caller) const;
    /// Describe a unique visible match without activation. Malformed keys give invalid_argument.
    /// Short selectors require full scope visibility before not_found or ambiguous can surface.
    [[nodiscard]] Result<Description> describe(const Caller& caller, std::string_view id,
                                               Selector selector = {}) const;
    /// Host only. Contains unfiltered identities and internal causes.
    /// Copy under synchronization. Allocation failure leaves retained causes available.
    [[nodiscard]] Result<RegistryDiagnostics> diagnostics() const;

    /// Invoke the exact C++ contract on one declared match with borrowed input.
    /// Use an exact selector unless the caller has complete resolution visibility.
    /// Denied access gives permission_denied. Saturation gives resource_exhausted.
    /// Calls serialize per instance. Stop cancels waiters but committed work may block.
    /// Success owns its output. Provider error codes require disclosure permission.
    template <RegistryContract C>
    [[nodiscard]] Result<typename C::Output> invoke(const Caller& caller, Selector selector = {},
                                                    const typename C::Input& input = {}) try {
        typename Binding::Frame<C> frame{input, {}};
        auto status =
            dispatch(caller, C::id, selector, typeid(Contract::Tag<C>), C::version, &frame);
        if (!status)
            return std::unexpected{std::move(status).error()};
        return std::move(*frame.result);
    } catch (const std::bad_alloc&) {
        return std::unexpected{Error{ErrorCode::resource_exhausted}};
    }

  private:
    friend Result<std::unique_ptr<Registry>> make_registry(RegistryOptions);
    struct Data;
    explicit Registry(RegistryOptions options);
    Result<void> start(std::stop_token token) override;
    Result<void> stop(const ShutdownContext& context) override;
    Result<void> dispatch(const Caller&, std::string_view, Selector, std::type_index,
                          ContractVersion, void*);
    std::unique_ptr<Data> data_;
};

/// Validate and index the entire composition without invoking authority or factories.
/// Consume options. Return exclusive ownership or publish nothing. Invalid composition
/// gives invalid_argument, excess or allocation failure resource_exhausted, and
/// synchronization setup failure internal_error.
[[nodiscard]] Result<std::unique_ptr<Registry>> make_registry(RegistryOptions options);

} // namespace universal
