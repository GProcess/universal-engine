# Contribution Registration and Discovery

## 1. Purpose

Task 035 establishes optional native contribution registration
and discovery. A contribution is a provided element, not
necessarily executable behavior. Native direct use remains
possible without a catalog.

No mandatory registry, plugin manager, payload schema,
inheritance, activation mechanism or external dependency
is introduced.

## 2. Responsibilities

| Concept | Responsibility |
| --- | --- |
| Contribution | Provided element with an independent identity |
| Registration | Publication in a selected scope |
| Discovery | Inspection and retrieval of matching candidates |
| Resolution | Selection according to applicable requirements |
| Binding | Establishment of compatible associations |
| Invocation | Request to perform behavior |

```mermaid
flowchart LR
    Definition["Contribution definition"] --> Registration["Optional registration"]
    Registration --> Discovery["Discovery"]
    Discovery -.-> Resolution["Resolution"]
    Resolution -.-> Binding["Binding"]
    Binding -.-> Invocation["Invocation"]
    Definition --> Native["Direct native use"]
```

The dashed relationships identify responsibilities outside Task 035,
not a mandatory execution pipeline. See [Resolution and Binding](resolution-binding.md)
for the initial native resolution and structural binding mechanisms.
Registration and discovery establish neither trust,
compatibility, operational readiness nor authority.

## 3. Public Interface

| Header | Responsibility |
| --- | --- |
| ue/contributions/ContributionDescriptor.hpp | Versioned contribution description and optional origin |
| ue/contributions/ContributionView.hpp | Borrowed common description and optional contract |
| ue/contributions/ContributionCatalog.hpp | Scoped registration, removal and discovery |
| ue/contributions/ContributionQuery.hpp | Availability and explicit discovery criteria |

Identity.hpp additionally defines ContributionId,
ContributionKindId and ExtensionId using the existing
qualified identity mechanism.

A descriptor owns its identity, independent version,
open kind and optional extension origin. The identity
grammar and exact comparison rules are unchanged.
Kind identifiers are not a closed enumeration of domains.

A supplied origin describes a claimed association. It is
not authentication, evidence of trust or proof of ownership.
The publishing host remains distinct from the claimed origin.
Dependencies and environmental prerequisites may be described
by future specialized definitions; no dependency resolver
or manifest parser is introduced here.

### Installed public declaration reference

All declarations below are in ue::contributions. Use
ContributionDescriptor.hpp, ContributionView.hpp, ContributionQuery.hpp
and ContributionCatalog.hpp from the installed include tree.

| ContributionDescriptor operation | Inputs and outcome |
| --- | --- |
| Create | ContributionId, SVersion, ContributionKindId and optional ExtensionId origin (absent by default), all by value; TResult<ContributionDescriptor>. Absent required ID or present-but-empty origin is invalid_argument. |
| HasValue | noexcept bool, both IDs present and optional origin valid. |
| Id, Kind, Origin | noexcept borrowed const references on const lvalues; const rvalue overloads deleted. |
| Version | noexcept SVersion by value. |

The descriptor owns metadata. It supports copy construction and
noexcept move construction, but not assignment or default construction.
The construction-key constructor is an implementation mechanism
requiring the private key; use Create. Moving invalidates the source
IDs and resets its optional origin.

| ContributionView operation | Inputs and outcome |
| --- | --- |
| Create | Const ContributionDescriptor reference wrapper and optional ContractView (absent by default); noexcept TResult<ContributionView>. Invalid associations are invalid_argument. |
| Descriptor | noexcept const descriptor reference. |
| Contract | noexcept optional ContractView by value. |
| CheckAssociations | noexcept TResult<void>, InvalidState for detectable invalid descriptor or contract. |

The view is copyable and assignable, without owning definitions; no
public default constructor is exposed. ContractView copies retain
borrowed associations, not independent definition copies.

EContributionAvailability has Unknown, Unavailable and Available
values. SContributionQuery has six optional fields, all absent by
default: Id, Kind and ContractIdentity borrow their respective const
typed IDs through reference wrappers; Version and ContractVersion
hold SVersion values; Availability holds EContributionAvailability.
Supplied criteria are conjunctive exact matches. A contract criterion
requires a contract. Unknown availability is not Available.

SContributionRegistration contains a ContributionView Contribution
and EContributionAvailability Availability (Unknown by default).
The registration is a value snapshot, not an independent owner of
the descriptor or contract.

| ContributionCatalog operation | Inputs and outcome |
| --- | --- |
| Default construction | Empty catalog. Copy/move construction and assignment deleted. |
| Register | ContributionView and optional availability (Unknown); TResult<void>. Validates associations and uniqueness of exact ID/version. |
| Find | const ContributionId& and SVersion; noexcept TResult<SContributionRegistration>, checked borrowed-definition snapshot. |
| Remove | Same key; noexcept TResult<void>. Removes registration without destroying borrowed definitions. |
| SetAvailability | Same key plus EContributionAvailability; noexcept TResult<void>. Checks associations before updating. |
| Discover | Optional const SContributionQuery&; TResult<vector<SContributionRegistration>>, owns result array but not referenced definitions. |
| Entries | noexcept span<const SContributionRegistration> on const lvalues, const rvalue overload deleted. |

Invalid key or query/availability input is invalid_argument, duplicate
registration is AlreadyExists, missing key is NotFound. A detectable
invalid catalog descriptor or applicable association is InvalidState.
FindIndex validates descriptor presence throughout the catalog;
Discover checks all associations, even entries that do not match.
Discover returns matches in registration order, including an empty
successful vector. Register and Discover may allocate and throw.
Successful mutation invalidates prior enumeration views. Remove
preserves the relative order of remaining registrations. Access
requires external synchronization and stable borrowed definitions.
Registration, discovery and availability neither activate a provider
nor authenticate its origin or establish eligibility or authority.

## 4. Associations and Extensibility

ContributionView borrows a descriptor and optionally
contains a copy of a ContractView. Contract definitions
remain independently owned. Create checks the supplied
associations; CheckAssociations checks their current
detectable state without executing contract callbacks.

Multiple contributions and versions may refer to one
contract. Distinct contract definitions may declare the
same identity and version without being equivalent.
A metadata-only contribution does not require a contract.

```mermaid
flowchart TD
    Native["Native contribution"] --> ViewA["ContributionView A"]
    Alternative["Alternative contribution"] --> ViewB["ContributionView B"]
    ViewA -.-> Contract["Shared contract definition"]
    ViewB -.-> Contract
    Custom["Consumer-defined object"] --> Descriptor["Common descriptor"]
    Custom --> Payload["Specialized native metadata"]
    ViewC["ContributionView C"] -.-> Descriptor
    ViewA --> Catalog["Selected catalog"]
    ViewB --> Catalog
    ViewC --> Catalog
```

The SDK example uses a consumer-defined cache policy
description with a MaximumEntries member. The catalog
inspects only the common descriptor. It neither interprets
nor recovers arbitrary specialized payloads. The example
does not implement a cache.

## 5. Scoped Registration and Ownership

ContributionCatalog owns its sequential registration storage.
It is noncopyable and nonmovable. Each registration borrows
externally owned definitions through its ContributionView.

The key is the contribution identity and exact numeric
version tuple within the selected catalog. Distinct
versions are accepted. Duplicate keys are rejected even
when the proposed registration is identical. No implicit
replacement, global uniqueness or newest-version selection
is provided.

```mermaid
flowchart TD
    Owner["Externally owned stable definitions"]
    A["Catalog A: id/version 1 and 2"]
    B["Catalog B: id/version 1"]
    A -.-> Owner
    B -.-> Owner
    A --> Copy["Copied registration"]
    Copy -.-> Owner
    A --> Remove["Remove exact key"]
    Remove --> Remaining["Other registrations retained"]
```

Register checks candidate associations, availability and
stored key validity before insertion. Remove identifies
the exact key, compacts the suffix in insertion order and
removes the last entry. Removal of an entry with an invalid
contract association remains possible if its key is valid.

Removal does not destroy definitions, unload code, revoke
authority or invalidate independently copied registrations
whose definitions remain valid.

Definitions and associated objects must remain alive and
stable. Successful mutations conservatively invalidate
previously obtained Entries views, including availability
updates. Find and Discover return copies of registrations,
not references to catalog storage. Such copies still borrow
the external definitions.

Access is single-threaded or externally synchronized.
No lifetime tracking, shared ownership or concurrent
hot-unload safety is established.

## 6. Availability and Discovery

Availability is a registration-local report. Its initial
default is Unknown. Register may receive an explicit report;
SetAvailability updates an existing exact key.

| State | Meaning |
| --- | --- |
| Unknown | No established availability report |
| Unavailable | Reported unavailable |
| Available | Reported available |

Reports are not operational guarantees or grants. A report
can become outdated. Copied results preserve the report at
the time of inspection.

SContributionQuery supports six optional exact criteria:

| Criterion | Match |
| --- | --- |
| Id | Contribution identity |
| Version | Contribution version |
| Kind | Open contribution kind |
| ContractIdentity | Declared contract identity |
| ContractVersion | Declared contract version |
| Availability | Reported availability |

All supplied criteria must match. An omitted criterion
is unrestricted. Explicit Unknown is not a wildcard.
A supplied contract criterion excludes contributions
without a contract. Query identity references must remain
valid and stable throughout the operation.

```mermaid
flowchart TD
    Query["Explicit query"] --> Valid{"Valid criteria?"}
    Valid -->|No| Invalid["Invalid argument"]
    Valid -->|Yes| Scan["Inspect registrations in insertion order"]
    Scan --> State{"Valid live associations?"}
    State -->|No| Failure["Invalid state; no result"]
    State -->|Yes| Match["Collect all matching registrations"]
    Match --> Results["Successful result, possibly empty"]
```

Discover checks all encountered associations, including
nonmatching entries. It returns all matches in insertion
order or an error without a partial result. An empty
successful result is normal. Find checks exact key
existence and the matching association. Entries provides
an unvalidated borrowed enumeration.

No callback, conversion, loading, ranking, selection,
binding or execution is performed by discovery.

## 7. Errors and Trust

| Error | Meaning |
| --- | --- |
| invalid_argument | Invalid definition, key, report or query criterion |
| InvalidState | Detectably invalid live stored definition or association |
| AlreadyExists | Exact registration key already present |
| NotFound | Exact registration key absent |

AlreadyExists and NotFound extend the stable engine error
category with values 2 and 3. Existing values are unchanged.

Refused operations leave the catalog unchanged. Allocation
and length exceptions may propagate from registration or
discovery. Registration insertion provides the strong
exception guarantee with the current registration type.
Discovery does not publish partially constructed results.

A moved-from stored descriptor is detectable while alive;
key-based operations reject such a catalog, which must be
discarded or reconstructed. No check can make a dangling
pointer safe to dereference. The host must preserve lifetimes,
control publication and establish trust. Metadata inspection
does not provide confinement of hostile native code.

```mermaid
flowchart LR
    Metadata["Declared metadata"] --> Discovery["Candidate discovery"]
    Discovery -.-> Compatibility["Compatibility and resolution"]
    Compatibility -.-> Binding["Binding"]
    Authority["Applicable authority"] -.-> Execution["Authorized execution"]
    Binding -.-> Execution
```

The latter responsibilities are outside Task 035.

## 8. Resource Costs

Observed x64 object sizes in bytes, excluding separately
allocated storage and borrowed definitions:

| Type | MSVC Debug | Other qualified Debug/Release |
| --- | ---: | ---: |
| ContributionId | 40 | 32 |
| ContributionKindId | 40 | 32 |
| ExtensionId | 40 | 32 |
| ContributionDescriptor | 144 | 120 |
| ContributionView | 40 | 40 |
| EContributionAvailability | 4 | 4 |
| SContributionRegistration | 48 | 48 |
| SContributionQuery | 88 | 88 |
| ContributionCatalog | 32 | 24 |

The enum has alignment 4; the other listed types have
alignment 8 in the measured configurations. These are
observations, not portable ABI guarantees.

For n entries and k discovery matches, exact key operations
and discovery use O(n) comparisons, excluding string
comparison cost. Removal preserves order by shifting the
suffix. Discover uses O(k) result storage; Entries and
Find use O(1) auxiliary storage. Registration can grow
the vector; removal does not reduce its capacity.
No arbitrary entry limit or mandatory index is introduced.

## 9. Performance Qualification

Local Release benchmarks use MSVC 19.51.36260.0,
GCC 16.2.1 and Clang 22.1.8, with IPO disabled.
Four catalog sizes (1, 16, 256 and 1024) are exercised
with preconstructed contract-associated definitions.
Timing and allocation instrumentation are separate.

The corrected runs complete 99 timing series, 693 samples
and 18,321,408 timed operations excluding warmups.
All 99 allocation series complete 99,000 iterations;
72,000 observe zero allocations, requested bytes and
deallocations, and 27,000 observe the expected allocations
with balanced deallocations. Three positive controls pass.

Median nanoseconds per operation at 1024 entries:

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Exact hit | 8505.859 | 2431.877 | 2069.758 |
| Exact miss | 2969.922 | 1306.979 | 1158.646 |
| Discover none | 4261.523 | 2063.787 | 2794.379 |
| Discover one | 9663.477 | 3091.225 | 3708.586 |
| Discover all | 8752.930 | 4559.045 | 5904.004 |
| Reject duplicate | 7435.352 | 2683.576 | 2197.191 |
| Update availability | 8415.430 | 2573.311 | 2200.426 |
| Remove and re-register | 14128.906 | 6761.092 | 5903.768 |

Single-match discovery and cold single registration
observe one allocation of 48 bytes and one deallocation
per operation in the corrected runs.

| All matches | MSVC allocations / bytes | GCC and Clang allocations / bytes |
| ---: | ---: | ---: |
| 1 | 1 / 48 | 1 / 48 |
| 16 | 8 / 2736 | 5 / 1488 |
| 256 | 15 / 45852 | 9 / 24528 |
| 1024 | 18 / 154017 | 11 / 98256 |

Requested bytes are cumulative allocator requests,
not peak memory or total process memory. The tracker
does not observe arbitrary system allocations.

The initial GCC cold registration scenario reported
zero allocations. The corrected benchmark separates
registration from destruction across translation units.
All three corrected runs observe materialized storage.
Allocation elision is the likely initial explanation,
not established through machine-code inspection.

The corrected cold medians are 71.507, 21.261 and
17.210 ns for MSVC, GCC and Clang respectively.
The scenario includes the additional external call.

The sequential catalog is retained for these workloads.
No timing threshold, universal scaling guarantee or
cross-environment performance claim is established.

## 10. Functional and Instrumented Qualification

The local functional and audit stages report 720 successful
ordinary CTest executions, including 66 successful executions
before the GCC Release removal correction. These are
executions across repeated configurations, not unique tests.

The installed SDK consumer passes 33 executions.
Fifty behavioral groups are added or extended by Task 035
according to the test design.

The audit exercises 257 stable definitions, removal of
every third entry, reverse re-registration, copied results
and invalid live identities. All six ordinary audit runs pass.

| Instrumented configuration | Tests | CTest seconds |
| --- | ---: | ---: |
| MSVC ASan | 23/23 | 1.68 |
| GCC ASan / UBSan / LSan | 23/23 | 0.28 |
| Clang ASan / UBSan / LSan | 23/23 | 0.24 |

All 69 instrumented executions pass without reported
sanitizer diagnostics. The audit does not prove complete
memory safety, thread safety or arbitrary allocation-failure
handling. The installed SDK consumer is not included in
the instrumented selection.

## 11. Integrated Qualification

All twelve ordinary build configurations complete successfully
with project warnings treated as errors. Eight configurations
execute tests; four configurations without test infrastructure
report empty test inventories.

| Configuration | Passed | CTest time (s) |
| --- | ---: | ---: |
| MSVC Debug | 45/45 | 6.32 |
| MSVC Release | 45/45 | 7.92 |
| GCC Debug | 47/47 | 3.55 |
| GCC Release | 47/47 | 5.02 |
| Clang Debug | 47/47 | 3.60 |
| Clang Release | 47/47 | 5.55 |
| MSVC without application | 29/29 | 6.28 |
| GCC without application | 29/29 | 5.57 |
| Total | 336/336 | 43.81 |

Task 035 completes 1,056 ordinary and 69 instrumented CTest
executions, including 41 installed SDK executions among
the ordinary tests. These counts include repeated executions
across stages and configurations, not unique tests.

All thirteen optional benchmark executable targets build
successfully with each of the three compilers, for 39 target
build qualifications. This regression step does not repeat
all benchmark measurements.

### Distribution Qualification

The Runtime, SDK and Complete profiles contain 5, 38
and 63 files respectively. All eleven distribution archives
complete their packaging qualification.

| Compiler | Runtime (bytes) | SDK (bytes) | Complete (bytes) |
| --- | ---: | ---: | ---: |
| MSVC | 32761 | 114900 | 302924 |
| GCC | 22724 | 37325 | 187317 |
| Clang | 21157 | 36145 | 185236 |

The library-only configurations produce additional SDK
archives of 114912 bytes with MSVC and 37323 bytes with GCC.
The eleven archives total 1092724 bytes.

The packaging process reports eleven generated SHA-256
checksums, twenty-four successful standalone scenarios,
eight successful independent archive SDK consumers,
eight SDK version validations and six verified binary
transfers.

Archive sizes describe the initial local qualification
snapshot before final documentation completion. They do
not establish deterministic archive sizes, authenticity
or reproducible binary output across environments.

The development archives measured here carried version 0.1.0.
These observations concern that snapshot. See the [roadmap](roadmap.md)
for current release status.

### Documentation Qualification

The Round 32 decision inventory contains all twelve
expected technical decisions. The project documentation
contains 86 Mermaid diagram blocks, including five
introduced by Task 035.

Diagram inventory verification does not establish
successful graphical rendering. Source formatting and
Git whitespace validation complete successfully.

## 12. Technical Decisions

| ID | Decision |
| --- | --- |
| CD-32-01 | Separate contribution description, registration, discovery, resolution, binding and invocation. |
| CD-32-02 | Use independent typed contribution and extension identities and versions with optional claimed origin. |
| CD-32-03 | Use open qualified contribution kinds and extensible specialized descriptions. |
| CD-32-04 | Borrow explicit contract associations and preserve implementation plurality. |
| CD-32-05 | Use caller-owned scopes and reject exact key collisions without replacement. |
| CD-32-06 | Own registration storage, borrow stable definitions and specify invalidation and synchronization responsibilities. |
| CD-32-07 | Validate before publication, preserve state on refusal and remove exact keys explicitly. |
| CD-32-08 | Distinguish reported availability from registration, readiness and authority. |
| CD-32-09 | Provide exact lookup and explicit filters, preserving all matches and documented order. |
| CD-32-10 | Preserve extensibility for provenance, dependencies and prerequisites without implicit trust or dependency resolution. |
| CD-32-11 | Use stable errors, deterministic scoped behavior and measured resource costs without mandatory indexing. |
| CD-32-12 | Qualify native extension and discovery without implementing loading, selection, binding, invocation or authority enforcement. |

## 13. Qualification Boundary

Task 035 provides initial evidence for scoped contribution
publication, discovery, extensibility, explicit lifetimes,
resource efficiency and external native SDK integration.
Initial native resolution and direct structural binding are described in
[Resolution and Binding](resolution-binding.md).
Use [dynamic invocation](dynamic-invocation.md) for checked execution
and [authority enforcement](authority-enforcement.md) for mediated effects.
The local Task 035 archive checks alone establish neither binary
reproducibility nor [milestone qualification](dynamic-foundation-qualification.md).

## 14. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Fundamental Error Semantics](error-semantics.md)
- [Dynamic Contracts](dynamic-contracts.md)
- [SDK Integration](sdk-integration.md)
- [Native Foundation Qualification](native-foundation-qualification.md)
