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

struct ContractVersion {
    std::uint32_t major, minor, patch;
    bool operator==(const ContractVersion&) const = default;
};

struct ContractReference {
    std::string id;
    ContractVersion version;
};

enum class OperationKind { read, write };

struct Requirements {
    OperationKind kind;
    std::vector<std::string> effects;
    std::vector<std::string> permissions;
    std::vector<ContractReference> members{};
};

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

struct NoInput {};

/// Opt in only for owned successes that contain no private diagnostics.
template <class T> struct PublicOutput {
    using Output = T;
    static T project(T&& value, bool) {
        return std::move(value);
    }
};

/// Views are borrowed for a single call. An instance requires a provider.
struct Selector {
    std::optional<std::string_view> provider{};
    std::optional<std::string_view> instance{};
};

enum class Activation { lazy, eager, disabled };
enum class ProviderState { disabled, inactive, activating, active, failed, stopping, stopped };
enum class Availability { unknown, available, unavailable, disabled };

/// The host establishes identity by binding its own context object to a request.
struct Caller {};

enum class Access { discover, resolve_scope, inspect, startup, activate, invoke, disclose_codes };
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

using Authority = std::function<Decision(const AccessRequest&)>;

class Provider;

/// Associate a contract with a trusted member function at composition time.
class Binding {
  public:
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
    template <class P> using Factory = std::function<Result<std::unique_ptr<P>>(std::stop_token)>;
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

struct RegistryLimits {
    std::size_t contracts{4096}, provider_types{256}, instances{1024}, bindings{16384};
    std::size_t operations{256}, per_instance{64};
};

struct RegistryOptions {
    std::vector<Contract> contracts;
    std::vector<Provider> providers;
    Authority authority;
    RegistryLimits limits{};
};

struct Description {
    Descriptor contract;
    std::string provider, instance;
    Availability availability;
};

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

struct RegistryDiagnostics {
    std::size_t contracts{}, provider_types{}, running{}, waiting{};
    std::vector<ProviderDiagnostics> providers;
    std::vector<Description> bindings;
};

/// Transfer ownership to make_runtime. Borrow only until Runtime destruction and join all users
/// before destruction. Consumer operations are synchronous and require a running Runtime.
class Registry final : public RuntimeComponent {
  public:
    ~Registry() override;
    bool requires_essential() const noexcept override;
    [[nodiscard]] Result<std::vector<Description>> list(const Caller& caller) const;
    [[nodiscard]] Result<Description> describe(const Caller& caller, std::string_view id,
                                               Selector selector = {}) const;
    /// Host only. Contains unfiltered identities and internal causes.
    [[nodiscard]] Result<RegistryDiagnostics> diagnostics() const;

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
[[nodiscard]] Result<std::unique_ptr<Registry>> make_registry(RegistryOptions options);

} // namespace universal
