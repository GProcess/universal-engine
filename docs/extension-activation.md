# Extension Activation

Task 056, M05. Optional host adapter, separate from loading and publication.
The base extension ABI 1.0 remains unchanged.

```mermaid
stateDiagram-v2
    [*] --> Loaded
    Loaded --> Loaded: pre-attempt refusal
    Loaded --> Activating: explicit approved request
    Activating --> Active: validated initialization
    Activating --> ActivationFailed: failed attempt
```

The noncopyable coordinator owns one loader and exact dependency plan.
Loading returns the canonical candidate index. No raw module or producer
instance pointer leaves the coordinator. The host can activate explicitly
after loading, once all selected required and optional relations are active.
Omitted dependencies are those already recorded in the resolved plan;
the activation adapter never silently omits a selected relation.

Activation requires fresh independent host evidence, an approving trust
policy and an explicit authorization/environment policy. A missing policy
refuses. Native code remains trusted and unconfined. The host must maintain
the established native execution environment throughout resolution and calls.
These policies do not confer an authority grant on the producer.

Activation negotiates a separate C ABI 1.0 through three canonical module
exports. Before calling the query or initialization, the host verifies
the address owner of every function. It verifies descriptor size and version.
Dynamic symbol lookup can execute native resolver code; therefore lookup
is conservatively treated as the beginning of a native attempt. Missing
exports or malformed responses fail the attempted activation permanently.
A load-only module may remain Loaded without requesting activation.

The initialization function receives a null opaque instance output owned
by the host for the call. Producer allocation and release remain entirely
within the producer. A successful response must provide non-null state.
A failed response or null successful output triggers exactly one cleanup
call; its status distinguishes confirmed contract cleanup from unconfirmed
cleanup. Neither implies rollback of arbitrary native effects. No cleanup
is called for an invalid interface, and arbitrary effects may remain.
Successful instances are owned logically by the coordinator. Their opaque
state and any residual state after failed cleanup remain associated with
the exact retained native attempt, even if the coordinator is destroyed.
The host must preserve coordinator lifetime for operational use.
[Controlled removal](extension-lifetime.md) is explicit and separately
authorized. Destruction does not call native cleanup, release or unload. The retained opaque value is not a usable pointer after
failed cleanup. Retention is bounded by the existing native attempt limit,
not a bound on producer-owned allocations or arbitrary effects.

A coordinator-wide atomic exclusion gate refuses concurrent and reentrant
mutating requests without waiting. State snapshots use atomic values.
Host code must keep the coordinator alive during all calls and serialize
incompatible access to the same producer across separate coordinators. No global
activation registry, background worker or automatic publication is
introduced by activation itself. Publication and removal use separate
adapters and share coordinator-wide exclusion.

The independent C fixtures cover load-only compatibility, valid activation,
invalid interface size and version, unknown query status, modified failed
query output, null successful instance, failure without state, partial
initialization and confirmed/unconfirmed cleanup. The producer allocates
actual instance memory and releases it only through its own cleanup.
The C++ consumer checks required and selected optional dependency ordering,
trust and authority refusals, deterministic concurrent and reentrant
refusal, and double activation. Independent marker events Q/I/C verify
that refusals do not enter the activation functions and that native
failure cleanup occurs exactly once, including a null output. The marker
does not exclude arbitrary effects of a dynamic symbol resolver.

Paired benchmarks compare seven activation-only operations against a
manually orchestrated single-candidate reference using the same protected
loader, trust clone, symbol provenance checks, negotiation and producer
callbacks. Loading and setup are outside each sample, with alternating
measurement order. Timing and allocation tracking use separate executables,
verify success, expected state and actual Q/I marker events, and check a
positive allocation control. Fixture marker I/O is included in both timing
paths, so the timings are not isolated activation dispatch costs.
Allocation-failure injection checks each observed activation allocation
before native attempt and verifies retry is possible. Native producer
allocations are not comprehensively instrumented. No timing threshold
or general rollback, memory-safety or concurrency guarantee is claimed.
Full pre/post integration qualification remains required.

## Installed public declaration reference

ActivationCoordinator owns one exact dependency plan through its loader.
Loading and activation are distinct; a loaded module is not an active producer.
Activation requires live dependency, trust and host authorization evidence. The
returned failure distinguishes attempted initialization, native status and
cleanup confidence. The owner and admitted environment must outlive applicable
native operations; no producer pointer is a public authority token.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### Activation.hpp

Include `ue/extension/Activation.hpp`; namespace `ue::extension`.

- `enum class EActivationState { Loaded = 1, Activating, Active, ActivationFailed, Quiescing, Deactivating, Retired, RemovalFailed };`
- `enum class EActivationReason { Busy, NotLoaded, InvalidState, DependencyInactive, ResourceExhausted, TrustRefused, AuthorityRefused, InterfaceUnavailable, InvalidInterface, InitializationFailed };`
- `enum class EActivationCleanup { NotRequired, Confirmed, Unconfirmed };`

**struct SActivationFailure**

- `EActivationReason Reason;`
- `bool Attempted = false;`
- `EActivationCleanup Cleanup = EActivationCleanup::NotRequired;`
- `ue_abi_status Status = UE_ABI_OK;`
- `ue_abi_status CleanupStatus = UE_ABI_OK;`

**Namespace declarations (continued)**

- `using ActivationAuthorization = bool (*)(const ExtensionMetadata&, void*) noexcept;`

**struct SActivationPolicy**

- `ActivationAuthorization Authorize = nullptr;`
- `void* Context = nullptr;`

**class ActivationCoordinator final**

- `explicit ActivationCoordinator(DependencyPlan plan) noexcept;`
- `ActivationCoordinator(const ActivationCoordinator&) = delete;`
- `ActivationCoordinator& operator=(const ActivationCoordinator&) = delete;`
- `ActivationCoordinator(ActivationCoordinator&&) = delete;`
- `ActivationCoordinator& operator=(ActivationCoordinator&&) = delete;`
- `[[nodiscard]] std::optional<EActivationState> State(std::size_t index) const noexcept;`
- `[[nodiscard]] std::expected<PreparedNativeArtifact, SNativeLoadFailure> PrepareNext(const std::filesystem::path& path, SNativeEnvironmentPolicy environment) noexcept;`
- `[[nodiscard]] std::expected<std::size_t, SNativeLoadFailure> LoadNext(PreparedNativeArtifact prepared, const ExtensionMetadata& observed, STrustPolicy trust, SNativeEnvironmentPolicy environment) noexcept;`
- `[[nodiscard]] std::expected<void, SActivationFailure> Activate(std::size_t index, const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy policy) noexcept;`
