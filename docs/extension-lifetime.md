# Extension Lifetime and Removal

Task 058, M05. Optional C++23 host adapter `ue/extension/NativeLifetime.hpp`
and independent C lifecycle ABI 1.0 in `ue/abi/Lifetime.h`. Existing base,
activation and contribution ABI layouts and entry points remain unchanged.
There is no mandatory global registry, background worker or change to
the core library dependency set.

## States and admission

```mermaid
stateDiagram-v2
    Loaded --> Quiescing: explicit withdrawal
    Active --> Quiescing: explicit withdrawal
    Quiescing --> Quiescing: outstanding leases or pre-attempt refusal
    Quiescing --> Retired: load-only, retained
    Quiescing --> Deactivating: admitted native attempt
    Deactivating --> Retired: instance released
    Deactivating --> RemovalFailed: uncertain native failure
```

The existing activation states retain their numeric values.
NativeLifetime borrows the exact nonmovable ActivationCoordinator.
Quiesce and Finish are explicit, synchronous, nonblocking requests
with structured phase/reason/status diagnostics. Both require fresh
trust evidence and explicit trusted host authorization/environment
attestation. Missing approval denies. The same coordinator atomic gate
protects load, activation, publication, invocation, lease acquisition,
withdrawal, lifecycle callbacks and OS reference release.

A running invocation (including its synchronous producer-to-host
effect callbacks and return) holds the gate. Competing or reentrant
removal requests return Busy without changing admission. No forced
interruption or waiting while holding the gate. After the call returns,
the host can explicitly retry. Quiesce admits a Loaded or Active
instance only; selected dependents already loaded must first reach
Retired. This covers selected optional as well as required relations.
ActivationFailed and RemovalFailed dependents conservatively block
dependency retirement. The first successful quiescence closes further
loading for the entire exact plan; already prepared artifacts cannot
be consumed. Unloaded candidates are abandoned, not silently loaded
against removed prerequisites. Other already loaded candidates may
activate only with all their selected dependencies Active.

## References and withdrawal

```mermaid
flowchart TD
    A["Active slot"] --> L["Acquire: tracked lease"]
    L --> D["Shared descriptor storage"]
    L --> P["Exact slot lease anchor"]
    A --> U["Legacy Entries/Discover"]
    U --> K["Permanent OS-reference retention pin"]
    A --> Q["Quiesce"]
    Q --> W["Stage replacement catalogs"]
    W -->|All staged| C["Close admission and swap all catalogs"]
    W -->|Failure| A
    C --> R["Reject all stale invocations"]
    C --> F["Finish only after lease count reaches zero"]
```

Count observes the catalog without borrowing a descriptor.
Acquire selects an exact published ID/version through the M03 catalog,
checks its Active instance and selected dependencies, and returns a
move-only ContributionLease. One shared anchor is allocated lazily per
activation slot, not per invocation or per lease. At most 4096 outstanding
leases per slot; the coordinator owns one anchor reference. A lease
shares the exact entry allocation, so its descriptor remains valid
even after the publication owner is destroyed. Its View is a borrowed
M03 view: the lease and host-owned canonical contract/representation
definitions must outlive all derived bindings and views. A moved-from
lease returns no view. No native pointer or unscoped producer callback
is exposed. No new leases can be admitted after quiescence. Once
quiescing, the anchor reference count can only decrease; Finish returns
OutstandingLeases until the coordinator is its sole owner.

The legacy Entries/Discover API remains available. Each exposed instance
gets an irreversible untracked-borrow flag. Because copied raw M03 views
cannot be counted, OS reference release is never attempted for that
instance. Legacy descriptors remain stable within the publication owner's
lifetime, including after withdrawal; old enumeration spans are invalidated
by mutation exactly as before. No guarantee for a legacy view used after
owner destruction. A lease is not a permission grant.

Publication owners form an intrusive list scoped to their coordinator;
no global list or additional heap allocation for registration. Owner
construction/destruction and catalog observation must be externally
serialized against coordinator operations; owners and coordinator must
remain alive during calls. Quiesce stages all affected replacement
catalogs before changing state. Failed allocation or validation leaves
all prior catalogs and state unchanged. Once staged, it closes loading
and instance admission, swaps every affected catalog under exclusion,
and clears withdrawn native invocation pointers. Descriptors remain
owned for existing raw or tracked borrowers. The existing per-owner
1024-entry bound counts retired descriptors too; no unbounded historical
catalog storage. A failed or successful withdrawal never makes an old
binding target a different instance. New owners cannot publish a
quiescing or retired slot. Removal of one instance preserves unrelated
catalog entries. Owner destruction alone never calls producer code.

## Producer lifecycle and OS references

```mermaid
flowchart TD
    Q["Quiescing; no active calls or leases"] --> A["Fresh trust / admission"]
    A --> N["Negotiate exact module lifecycle ABI"]
    N --> D["Deactivate: drain producer activity"]
    D --> R["Release: producer allocator"]
    R --> S{"All native release conditions established?"}
    S -->|No| K["Retired; OS reference retained"]
    S -->|Yes| O["Release own OS loader reference"]
    O --> T["Retired; reference released"]
    N -->|Failure| F["RemovalFailed; retain"]
    D -->|Failure| F
    R -->|Failure| F
    O -->|Failure| F
```

The separate lifecycle descriptor is four uint32_t fields (16 bytes):
size, ABI major, ABI minor and flags. Only flag bit zero is defined
(module release eligible). Query, deactivate and release exports must
resolve to the exact loaded module. Symbol lookup may execute native
resolver code; treat it as the start of the attempt. The producer
deactivation contract synchronously stops and drains all instance
activity and unregisters producer callbacks. Release is called exactly
once after successful deactivation and frees producer-owned state.
Neither function throws or retains host inputs. The host clears
the opaque instance only on confirmed release. Any attempted failure,
including a missing legacy interface, malformed version/flags,
failed deactivation or ambiguous release, transitions to RemovalFailed.
No retry, no automatic cleanup fallback, no revival or implicit
reactivation, no guarantee of rolling back arbitrary native effects.
The catalog stays withdrawn. A load-only slot with no negotiated
active instance can retire logically; its native reference is retained.

Physical release is deliberately stricter than logical retirement.
A successful instance release, no active calls, no outstanding leases,
no legacy untracked exposure, producer eligibility and a distinct
affirmative host Unload policy are all necessary. This last policy
must independently establish and maintain the exact trusted native
environment through OS destructors: no threads, external callback
registrations, native users, imports/aliases, other coordinator or
loader references or destructors that make releasing the host
reference unsafe. A true callback is an attestation, not automatic
verification or confinement. If conditions are not established,
retire with the reference retained and identify why. Trusted producer
cooperation remains essential.

On Windows the final operation is FreeLibrary; on glibc Linux it is
dlclose. Success means this host reference was released, not proof
that the OS unmapped every byte or every native alias. Failed OS
release is terminal with native error domain/code where available.
Retain the protected file and attempt slot until process exit, even
on successful reference release; this preserves previous lifetime
attempt/byte limits and prevents protected loader-path reuse. In
particular, no stale /proc/self/fd name can be repurposed by this
adapter. No global process-wide unloading proof is claimed. Failed
activation/load attempts remain retained under their earlier contract.

## Qualification

The independent C producer variants implement the same publication
fixture with a separate lifetime ABI, and legacy, bad flags, bad
version/status, deactivation failure, release failure after freeing,
and producer-retention variants. The consumer verifies producer marker
sequence L/D/R and no native attempts on refusals; logical retirement,
conditional OS reference release and all retention dispositions;
tracked move and owner lifetime, the lease bound, exact stale binding
refusal, withdrawal across multiple publication owners, required and
selected optional reverse dependency order, load-only compatibility,
and permanent failure without retry. A deterministic latch holds an
actual protected effect callback while competing and reentrant
withdrawal/finish are refused. No arbitrary untrusted binary executes.

Separate Release timing and allocation executables compare seven
withdraw-and-release operations on a two-entry known fixture with
an independently orchestrated reference using the same protected loader,
canonical catalog, two trust checks, exact native symbol ownership,
negotiation, deactivation and release. Loading, activation and initial
publication occur outside measurements. Both retain the OS reference;
timing includes marker I/O and excludes neither producer deactivation
nor release. Allocation releases include storage allocated during setup;
report allocation and release counts separately. No production timing
guarantee or exhaustive native allocator interception. Positive
allocation control and observed-attempt injection qualify first lease
acquisition, atomic quiescence and pre-attempt Finish refusals, with
retry and marker/state checks. Full Windows/Linux installed SDK,
optional builds, sanitizer and pre/post archive qualification remain
required.

[Controlled replacement](extension-replacement.md) uses independent
coordinators and an explicit operational facade. The original plan's
closed admission is never reopened; a replacement generation does not
reuse its native instance, catalog or lease anchor.

## Installed public declaration reference

Quiesce closes admission and withdraws publication batches subject to
dependencies and live authorization. Finish does not wait for outstanding
leases. Instance release and module disposition are independently reported.
Unload requires a separate positive host attestation covering external users,
callbacks, imports and native threads through destruction. ReferenceReleased is
not a general proof of OS unmapping. The coordinator must remain live;
destructors do not initiate native lifecycle work.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### NativeLifetime.hpp

Include `ue/extension/NativeLifetime.hpp`; namespace `ue::extension`.

- `enum class ERemovalPhase { Admission, Withdrawal, Negotiation, Deactivation, InstanceRelease, ModuleRelease };`
- `enum class ERemovalReason { Busy, InvalidState, DependentPresent, OutstandingLeases, ResourceExhausted, InvalidCatalog, TrustOrAuthorityRefused, InterfaceUnavailable, InvalidInterface, DeactivationFailed, InstanceReleaseFailed, ModuleReleaseFailed };`

**struct SRemovalFailure**

- `ERemovalPhase Phase;`
- `ERemovalReason Reason;`
- `bool Attempted = false;`
- `bool InstanceReleased = false;`
- `ue_abi_status Status = UE_ABI_OK;`
- `ENativeErrorDomain Domain = ENativeErrorDomain::None;`
- `std::uint64_t NativeCode = 0;`

**Namespace declarations (continued)**

- `enum class EModuleDisposition { RetainedLoadOnly, RetainedUntrackedBorrow, RetainedProducerPolicy, RetainedHostPolicy, ReferenceReleased };`

**struct SRemovalReceipt**

- `bool InstanceReleased = false;`
- `EModuleDisposition Module = EModuleDisposition::RetainedLoadOnly;`

**struct SRemovalPolicy**

- `SActivationPolicy Admission;`
- `SActivationPolicy Unload;`

**class NativeLifetime final**

- `explicit NativeLifetime(ActivationCoordinator& coordinator) noexcept;`
- `NativeLifetime(const NativeLifetime&) = delete;`
- `NativeLifetime& operator=(const NativeLifetime&) = delete;`
- `NativeLifetime(NativeLifetime&&) = delete;`
- `NativeLifetime& operator=(NativeLifetime&&) = delete;`
- `[[nodiscard]] std::expected<void, SRemovalFailure> Quiesce(std::size_t index, const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy admission);`
- `[[nodiscard]] std::expected<SRemovalReceipt, SRemovalFailure> Finish(std::size_t index, const SHostEvidence& evidence, STrustPolicy trust, SRemovalPolicy policy);`
