# Native Contribution Publication and Invocation

Task 057, M05. The official product release is a separate gate from
qualification of this interface and its development candidate.

## Scope

The optional host adapter `ue/extension/NativePublication.hpp` bridges
an active native instance to existing M03 contributions, contracts,
resolution, binding, invocation and authority. The separate C header
`ue/abi/Contribution.h` defines contribution ABI 1.0; existing base and
activation ABI layouts and entry points are unchanged. No global
registry, serializer, scheduler, new mandatory dependency or unload
mechanism is introduced.

```mermaid
flowchart TD
    A["Exact active instance"] --> T["Current trust and authorization"]
    T --> Q["Negotiate contribution ABI"]
    Q --> D["Copy and validate descriptions"]
    H["Stable host canonical contracts"] --> D
    D --> S["Stage whole catalog"]
    S -->|All valid| P["Commit complete batch"]
    S -->|Failure| F["Keep previous catalog"]
    P --> B["M03 resolution and binding"]
    B --> I["M03 invocation admission"]
    I --> N["Exact producer call"]
    N --> O["Validated owned outputs"]
```

## Initial binary profile

On the qualified x64 targets, natural alignment and the platform C
calling convention apply. Query output is four uint32_t fields (16 bytes):
size, ABI major, ABI minor and count. The description is 416 bytes:
eight uint32_t fields (size, profile, contribution version and contract
version, with three components each), followed by three 128-byte char
arrays (identity, kind, contract identity; offsets 32, 160, 288).
Each array contains a canonical qualified identifier, a NUL and zero
padding. Count must be 1 through 64; the scoped catalog admits at most
1024 entries. Host outputs are naturally aligned, live caller-owned
objects with accurate stated capacity. Query and description failure
must leave outputs unchanged; failed outputs are never consumed.
Unknown status, unsupported ABI, malformed size or count are refused.

The initial supported profile is deliberately narrow: one required
named input `input` and one required named output `output`, each
associated with a host canonical uint64_t native representation. The
host explicitly selects stable canonical contract definitions by exact
identity and version. The producer does not supply executable
validators, arbitrary C++ types or borrowed representation definitions.
Unsupported shapes and declaration coverage are rejected. Profile 1
requires complete effect and authority coverage with neither kind
declared. Profile 2 requires complete coverage, exactly one effect and
at least one authority requirement; the selected host operation must
accept and return uint64_t values. Additional representations and
integration technologies can extend the versioned interface separately.

Invoke receives the exact opaque active instance, the validated ordinal,
a scalar input, an output capacity, output storage, a written-byte count
initialized to zero and an optional scoped effect bridge. Successful
output must report eight bytes; host-owned output is validated by M03.
On failure no result is published. Unknown raw status is preserved in
the structured host failure and mapped to protocol error.

## Publication ownership and coherence

NativePublication is a noncopyable, nonmovable owner scoped to one
ActivationCoordinator. It refuses inactive instances, inactive selected
dependencies, duplicate publication of the same instance and concurrent
or reentrant operations. The trusted host supplies current observed
metadata/digest and explicit authorization before symbol lookup.
Native symbol provenance uses the corresponding loaded module.
Descriptions are copied into owned canonical contribution descriptors;
origin comes from the exact active module metadata, never a producer
claim. Matching canonical contract definitions remain host-owned and
borrowed, with the same stable-association lifetime contract as M03.

Existing and proposed registrations are checked in a temporary catalog.
Duplicates or invalid/unsupported descriptions, ambiguity and allocation
failure leave the observable prior catalog unchanged. After reserving
owner capacity, noexcept owner moves and a catalog swap commit the
whole batch. Enumeration views are invalidated by successful publication;
existing descriptors remain stable. Discovery and resolution are
observational and use the existing M03 catalog and resolution algorithms.
No partial operational batch or automatic invocation is exposed.
An explicit retry after a refused publication is possible; this is not
a promise to undo arbitrary effects of trusted native code.

## Invocation and authority

```mermaid
flowchart LR
    B["Exact published binding"] --> A["Current host trust/admission"]
    A --> M["M03 validation and admission"]
    M --> N["Producer scalar call"]
    N -->|"Protected profile only"| C["Scoped C callback"]
    C --> E["ProtectedEffectAccess::Perform"]
    E --> G["Current effect authority"]
    G --> R["Host-selected protected operation"]
    R --> N
    N --> V["M03 output/condition validation"]
```

The adapter rechecks the exact published descriptor, contract associations,
active module, retained instance, supported profile, current trust and
host authorization before entering the M03 pipeline. M03 admission
is independently required; publication confers no held authority.
The effect-free path uses InvocationEndpoint and Invoke. The protected
path uses the exact EffectBindings, ProtectedInvocationEndpoint and
InvokeProtected; complete authority preflight and effect-time checks
remain in M03. The bridge exposes only ordinal zero, a scalar request,
capacity and scalar response. It never gives the producer an authority
grant or raw host target. Unsupported mapping types are refused before
producer execution. Bridge refusals and exceptions are latched so
ignored errors cannot publish a successful result. Operational failure
after a successful effect does not roll back that effect.

NativeInvocationResult preserves M03 failure, whether the producer
was actually called and its raw status. Host exceptions caught by the
adapter are identified separately; their coarse admission/execution
phase reflects whether native execution was entered. No C++ exception
crosses the C boundary. This is a trusted-native protocol, not sandboxing:
arbitrary pointers, inaccurate capacity, retained callback context,
asynchronous use and malicious native behavior are outside the contract.
The host must maintain the trusted environment throughout each call.

## Lifetime and synchronization

```mermaid
flowchart LR
    C["ActivationCoordinator"] --> R["Retained module and instance"]
    P["NativePublication"] --> C
    P --> D["Owned contribution descriptors"]
    P -. borrows .-> H["Host contracts and representations"]
    I["Synchronous invocation"] -. borrows .-> D
    I -. borrows .-> R
    O["Owned output payloads"] -. borrows .-> H
```

Coordinator-wide atomic exclusion refuses overlapping or reentrant
mutating/native calls without blocking. Catalog enumeration and discovery,
publication owner construction and destruction require external
synchronization against coordinator operations. Keep the coordinator,
publication owner, canonical definitions, input values, grants and
host mappings alive for applicable borrowers and calls. Do not retain
the C bridge or any invocation output pointer.

[Native lifetime and removal](extension-lifetime.md) extends this
contract with tracked contribution leases and coherent withdrawal.
Legacy enumeration/discovery borrows permanently disqualify OS reference
release for the exposed instance; borrowed descriptors remain stable
until the publication owner is destroyed. Enumeration spans are still
invalidated by mutation. Prefer Count for observation without borrowing
and Acquire for tracked references. A lease also owns descriptor storage,
but its canonical contract definitions must remain alive. Stale bindings
cannot invoke after quiescence. No forced interruption or unqualified
native unload is permitted.

## Qualification

Independent C11 shared producers and a C++23 consumer test successful
publication, missing symbols, incompatible versions, malformed count
and description, unsupported profile, unknown status, duplicate keys,
ambiguous and missing canonical contracts, failed batch preservation,
exact resolution/binding, wrong origin/association, current admission,
content validation, malformed outputs and producer errors. Independent
producer marker events verify no native contribution callback before
admission, and exact calls on success or failure. Protected invocation
uses a host-owned typed operation and explicit grant; missing grants
refuse before producer invocation, and an ignored bridge refusal and
a residual effect on producer failure are exercised. Latches establish
deterministic concurrent refusal; a nested host policy tests reentrancy.

Paired Release timing and allocation executables compare seven
publications and seven invocations to a separately orchestrated
known-fixture reference using the same C ABI, trust clone, host
canonical contracts and M03 validation. Loading and activation are
outside the measurements. The publication measurements include
scoped owner construction/destruction; the reference uses a fixed
two-entry owner for the known fixture, not a generic publisher.
Invocation measures a single validated output and includes result
destruction. Marker I/O is included in both paths; the times do not
isolate dispatch cost or provide a performance guarantee. Separate
allocation instrumentation has a positive control, checks balanced
allocations/releases for measured operations and injects every observed
publication and invocation allocation attempt. Publication injection
checks no partial publication and explicit retry; invocation injection
checks actual producer entry. Producer C allocations are not fully
instrumented. Installed SDK examples, optional configurations,
sanitizers and full pre/post qualification remain applicable.

## Installed public declaration reference

Publication is explicitly admitted against an active instance and canonical
host contracts. Entries and discovery are borrowed metadata snapshots, not
lifetime leases or authorization. Acquire retains a scoped contribution lease;
keep the coordinator and canonical definitions alive. Invocation performs fresh
trust/admission checks and retains native status and conservative call facts;
protected invocation uses host-owned effect mappings and current grants.
External synchronization is required for owner and enumeration lifetimes.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### NativePublication.hpp

Include `ue/extension/NativePublication.hpp`; namespace `ue::extension`.

- `enum class EPublicationPhase { Admission, Query, Description, Validation, Commit };`

**struct SPublicationFailure**

- `EPublicationPhase Phase;`
- `std::error_code Error;`
- `bool Attempted = false;`
- `ue_abi_status Status = UE_ABI_OK;`

**struct SNativeInvocationFailure**

- `invocation::SInvocationFailure Failure;`
- `bool ProducerCalled = false;`
- `ue_abi_status Status = UE_ABI_OK;`
- `bool HostException = false;`

**Namespace declarations (continued)**

- `using NativeInvocationResult = std::expected<invocation::InvocationOutputs, SNativeInvocationFailure>;`
- `inline constexpr std::size_t MaxNativeContributionLeases = 4096;`

**class ContributionLease final**

- `ContributionLease(const ContributionLease&) = delete;`
- `ContributionLease& operator=(const ContributionLease&) = delete;`
- `ContributionLease(ContributionLease&&) noexcept = default;`
- `ContributionLease& operator=(ContributionLease&&) = delete;`
- `[[nodiscard]] std::optional<contributions::ContributionView> View() const& noexcept;`
- `std::optional<contributions::ContributionView> View() const&& = delete;`

**class NativePublication final**

- `explicit NativePublication(ActivationCoordinator& coordinator);`
- `~NativePublication();`
- `NativePublication(const NativePublication&) = delete;`
- `NativePublication& operator=(const NativePublication&) = delete;`
- `NativePublication(NativePublication&&) = delete;`
- `NativePublication& operator=(NativePublication&&) = delete;`
- `[[nodiscard]] std::span<const contributions::SContributionRegistration> Entries() const& noexcept;`
- `std::span<const contributions::SContributionRegistration> Entries() const&& = delete;`
- `[[nodiscard]] TResult<std::vector<contributions::SContributionRegistration>> Discover(const contributions::SContributionQuery& query = {}) const;`
- `[[nodiscard]] std::size_t Count() const noexcept;`
- `[[nodiscard]] TResult<ContributionLease> Acquire(const information::ContributionId& id, SVersion version);`
- `[[nodiscard]] std::expected<void, SPublicationFailure> Publish(std::size_t index, std::span<const contract::ContractView> contracts, const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy policy);`
- `[[nodiscard]] NativeInvocationResult Invoke(const contributions::ContributionBinding& binding, contract::ArgumentSequenceView inputs, const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy admission, invocation::SInvocationPolicy policy = {});`
- `[[nodiscard]] NativeInvocationResult InvokeProtected(const contributions::ContributionBinding& binding, contract::ArgumentSequenceView inputs, const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy admission, authority::EffectBindings effects, authority::AuthorityScopeView scope, invocation::SProtectedInvocationPolicy policy = {});`
