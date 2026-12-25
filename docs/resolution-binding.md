# Resolution and Binding

## 1. Scope

Task 036 establishes native contract comparison, explicit and automatic
contribution resolution, and direct structural binding. These mechanisms
are independent of any mandatory catalog, invocation engine or authority
service. For integrated M03 results see the [dynamic foundation
qualification](dynamic-foundation-qualification.md).

```mermaid
flowchart LR
    Discovery["Optional discovery"] --> Scope["Caller-selected scope"]
    Scope --> Resolution["Resolution"]
    Request["Requested contract"] --> Resolution
    Resolution --> Binding["Structural binding"]
    Direct["Caller-selected contribution"] --> Binding
    Request --> Binding
    Binding -.-> Invocation["Dynamic invocation: Task 037"]
    Authority["Authority: Tasks 038–039"] -.-> Invocation
```

The diagram is not a mandatory execution pipeline. Native direct use
remains possible. No business behavior, activation, conversion or grant
of authority is performed by these mechanisms.

## 2. Public Interface

| Header | Responsibility |
| --- | --- |
| ue/contract/ContractCompatibility.hpp | Directional contract comparison and SContractComparison |
| ue/contributions/ContributionResolution.hpp | Requirements, eligibility, explicit and automatic resolution |
| ue/contributions/ContributionBinding.hpp | Checked borrowed structural association |

ContractDeclarations supports candidate-aware mandatory property assessment
through AssessMandatoryProperties, while the existing CheckMandatoryProperties
interface remains available. ContributionCatalog and SContributionQuery
provide registration enumeration and reusable query criteria.
The stable engine error category additionally provides Ambiguous (4).

### Installed comparison, binding and resolution declarations

Include ue/contract/ContractCompatibility.hpp. SContractComparison
contains five bool fields, default false: SameSignature,
SameConditions, SameDeclarations, IdentityMatches and VersionMatches.
InputCompatibility, OutputCompatibility and DirectCompatibility are
information::ECompatibility fields defaulting to Undetermined.
HasMatchingAssociations is a const noexcept bool over the first three
flags; HasMatchingMetadata is a const noexcept bool over the identity
and version flags. CompareContracts takes requested and offered
ContractView values and returns noexcept TResult<SContractComparison>.
It checks live associations and named requirements before comparison;
no callback executes. Invalid definitions propagate their error.
An incompatible result is a successful comparison, not an error.

Include ue/contributions/ContributionBinding.hpp. ContributionBinding
is a borrowed structural value, noexcept copy/move constructible,
not default constructible or assignable.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | Requested ContractView and ContributionView by value; noexcept TResult<ContributionBinding>. |
| RequestedContract, Contribution | noexcept copies of borrowed views. |
| CheckAssociations | noexcept TResult<void>; validates requested contract, contribution and exact direct contract compatibility. |

Missing offered contract or non-Compatible direct comparison is
operation_not_supported. Other structural errors propagate. Binding
does not retain catalog entries or establish availability, mandatory
property satisfaction, authorization or execution readiness.

Include ue/contributions/ContributionResolution.hpp. The remaining
declarations are in ue::contributions.

| Declaration | Values or fields |
| --- | --- |
| EResolutionEligibility | Undetermined, Eligible, CriteriaMismatch, Unavailable, MissingContract, IncompatibleContract, AdaptationRequired, UnsatisfiedProperties. |
| ResolutionPropertyAssessmentOperation | Function pointer TResult<contract::SPropertyAssessment>(const SContributionRegistration&, const contract::ContractDescriptor&, const contract::ContractProperty&). |
| SResolutionRequirements | Contract (ContractView), Query (SContributionQuery, default empty), AssessProperty (callback, default null). |
| ResolutionPreferenceOperation | Function pointer TResult<std::weak_ordering>(const SContributionRegistration&, const SContributionRegistration&). Greater means first candidate preferred; successful policy must define a stable strict weak ordering. |

| Public function | Inputs and outcome |
| --- | --- |
| AssessContribution | Const registration and const requirements references; TResult<EResolutionEligibility>. |
| ResolveExplicit | Span<const SContributionRegistration>, const ContributionId&, SVersion, const requirements reference; TResult<SContributionRegistration>. |
| ResolveAutomatic | Same candidate span and requirements reference, optional preference callback (null); TResult<SContributionRegistration>. |

Assessment validates requirements and candidate before matching
criteria, requiring Available, an offered contract, Compatible direct
comparison and satisfied mandatory properties. Null property assessor
supplies no positive evidence. Ineligibility is an enum result, while
invalid structure or callback failure is an error.

Explicit resolution validates all candidates, rejects repeated exact
selected keys as Ambiguous before assessment, returns NotFound for
a missing key and operation_not_supported for a selected ineligible
candidate. It never substitutes another registration. Automatic
resolution validates all candidate associations first, then assesses
each in supplied order. No criteria match is NotFound; matches but
no eligible candidate is operation_not_supported. Multiple eligible
candidates without a unique preferred maximum are Ambiguous. A
strictly better candidate replaces the current best and clears its
previous tie; an equivalent candidate marks a tie. Invalid queries
or absent explicit IDs are invalid_argument; invalid candidate
availability is InvalidState. Errors propagate rather than being
treated as a negative preference or ineligibility.

Resolution callbacks may throw; the functions are not noexcept.
Returned registrations copy borrowed definitions and availability
snapshots. Keep scope, associations and callback code live and stable.
Selection does not reserve a provider, grant authority or execute
business behavior.

## 3. Contract Comparison

CompareContracts(requested, offered) returns TResult<SContractComparison>.
It checks detectable live contract associations and referenced native
representations before comparing. The result distinguishes signature,
conditions and declarations association identity, declared contract
identity/version matches, directional input/output compatibility and
direct contract compatibility.

```mermaid
flowchart TD
    Start["Requested and offered views"] --> Check{"Valid live associations?"}
    Check -->|No| Error["InvalidState"]
    Check -->|Yes| Same{"Same signature and facets?"}
    Same -->|Yes| Direct["Compatible: direct association"]
    Same -->|No| Shape["Compare named inputs and outputs"]
    Shape --> Mismatch{"Established mismatch?"}
    Mismatch -->|Yes| Refuse["Incompatible"]
    Mismatch -->|No| Unknown["Undetermined"]
```

Inputs are compared from the request to the offer. Outputs are compared
from the offer to the request. Each source name must be accepted by the
target, and each required target name must be required by the source.
Native representation compatibility is reused. Independent signatures
may have compatible information shapes without establishing semantic
equivalence of the contracts. Different conditions or declarations
alone do not establish incompatibility.

Equal identity and version metadata do not authorize substitution.
Only the same valid signature and same condition/declaration associations
establish initial direct compatibility. Adaptable is retained in the
shared vocabulary, but this implementation does not construct an
adaptation plan. No condition, content validator or property assessment
callback is executed by structural comparison.

## 4. Resolution Requirements and Eligibility

SResolutionRequirements holds a borrowed ContractView, optional
SContributionQuery criteria and an optional ResolutionPropertyAssessmentOperation.
The candidate scope is a span of registrations supplied by the caller.
It may come from a catalog, discovery results or another native source.

```mermaid
flowchart TD
    Candidate["Candidate and requirements"] --> Valid{"Valid top-level associations?"}
    Valid -->|No| Error["Error"]
    Valid -->|Yes| Criteria{"Query matches?"}
    Criteria -->|No| Mismatch["CriteriaMismatch"]
    Criteria -->|Yes| Available{"Available?"}
    Available -->|No| Unavailable["Unavailable"]
    Available -->|Yes| Contract{"Offered contract?"}
    Contract -->|No| Missing["MissingContract"]
    Contract -->|Yes| Compare{"Direct compatibility"}
    Compare -->|Not compatible| Rejected["Undetermined / IncompatibleContract / AdaptationRequired"]
    Compare -->|Compatible| Properties{"Mandatory properties satisfied?"}
    Properties -->|No| Unsatisfied["UnsatisfiedProperties"]
    Properties -->|Yes| Eligible["Eligible"]
```

AssessContribution returns a diagnostic eligibility value or an error.
All supplied query criteria are conjunctive. Available is required even
if the query requests Unknown or Unavailable. Missing contracts are
not eligible. A declared mandatory property is assessed with the explicit
candidate-aware policy; absent evidence fails closed. Policy errors and
exceptions propagate. Assessment is not a readiness guarantee or authority.

The request and top-level candidate associations are checked before
resolver policy callbacks. Nested representation validity is checked
during comparison; a filtered-out candidate is not necessarily deeply
validated. Callers must keep the scope and definitions stable throughout
the operation, including during callbacks.

## 5. Explicit and Automatic Resolution

ResolveExplicit identifies an exact contribution identity and numeric
version in the supplied scope. It rejects duplicate matching keys before
eligibility assessment, never silently substitutes another version, and
returns a registration copy. Top-level invalid scope state takes precedence
over duplicate or missing key outcomes.

ResolveAutomatic assesses the scope and selects a unique eligible candidate.
No version or registration-order preference is implicit. An optional
ResolutionPreferenceOperation returns TResult<std::weak_ordering>; greater
means the first candidate is preferred. The policy must define a stable
strict weak ordering. A tie at the best rank is ambiguous; a later better
candidate clears an earlier lower-rank tie.

```mermaid
flowchart TD
    Start["Checked request and scope"] --> Next["Assess next candidate"]
    Next --> Eligible{"Eligible?"}
    Eligible -->|No| Continue{"More candidates?"}
    Eligible -->|Yes| Rank["Update provisional best and tie state"]
    Rank --> Continue
    Continue -->|Yes| Next
    Continue -->|No| Final{"Final best rank"}
    Final -->|None| No["NotFound or operation_not_supported"]
    Final -->|Unique| Yes["Copied registration"]
    Final -->|Tie| Ambiguous["Ambiguous"]
```

Neither resolver hides policy errors behind provisional success or
ambiguity. The automatic resolver does not deduplicate caller-supplied
entries. The ordering precondition is not dynamically proven; arbitrary
callbacks may have effects and their error ordering may vary.
Neither resolver invokes candidate business behavior.

| Outcome | Error |
| --- | --- |
| Invalid request criteria or explicit identity | invalid_argument |
| Detectably invalid live association or registration state | InvalidState |
| Explicit key absent, or automatic scope empty / no query match | NotFound |
| Explicit key present but rejected, or automatic matches all ineligible | operation_not_supported |
| Duplicate explicit key or tied automatic best rank | Ambiguous |
| Policy failure | Original error or exception |

## 6. Direct Binding and Lifetime

ContributionBinding::Create(requested, contribution) checks the requested
contract, contribution associations, presence of the offered contract and
established direct compatibility. CheckAssociations repeats these checks.
The private constructor prevents ordinary unchecked construction.

```mermaid
flowchart TD
    Owner["Externally owned stable definitions"]
    Catalog["Optional catalog storage"] --> Snapshot["Copied registration"]
    Snapshot -.-> Owner
    Binding["ContributionBinding"] --> Request["ContractView by value"]
    Binding --> Contribution["ContributionView by value"]
    Request -.-> Owner
    Contribution -.-> Owner
    Catalog -.-> Owner
```

Binding is copy/move constructible, non-default-constructible and
nonassignable. It owns neither metadata nor a catalog entry. A move
copies the lightweight views. Accessors return views by value.
Catalog mutation may invalidate enumeration spans, but does not revoke
an independently retained registration or structural binding while its
definitions remain valid. Availability and mandatory property satisfaction
are not part of binding; a caller-selected metadata-only contribution
without a contract cannot be bound.

Live moved-from objects may be detected as invalid. Destroyed objects
cannot safely be inspected. Ownership, lifetime and synchronization
remain caller obligations. No automatic activation, trust establishment,
authority token, conversion execution, hot-unload safety or revocation
is introduced.

## 7. Native SDK Usage

With live requested and contribution definitions, the caller may use:

```cpp
const ue::contributions::SResolutionRequirements requirements{requested};
const auto selected = ue::contributions::ResolveAutomatic(
    catalog.Entries(), requirements);

if (!selected)
{
    return std::unexpected(selected.error());
}

const auto binding = ue::contributions::ContributionBinding::Create(
    requested, selected->Contribution);

if (!binding)
{
    return std::unexpected(binding.error());
}

// Structural association only. No invocation or authority is established.
return binding;
```

This fragment assumes an enclosing function returning
TResult<ContributionBinding> and stable external definitions.
The installed SDK consumer additionally demonstrates exact selection,
ambiguity, caller-defined version preference and direct binding without
resolution. No mandatory registry or executable association is required.

## 8. Resource Costs

Observed x64 object layouts across six ordinary configurations:

| Type | Size (bytes) | Alignment (bytes) |
| --- | ---: | ---: |
| SContractComparison | 20 | 4 |
| EResolutionEligibility | 4 | 4 |
| SResolutionRequirements | 120 | 8 |
| ContributionBinding | 64 | 8 |

These are measured object sizes, not portable ABI guarantees or total
memory consumption. Binding contains a 24-byte ContractView and a
40-byte ContributionView in those configurations.

For n candidates, resolution uses linear scope traversal and constant
auxiliary storage, excluding contract and policy costs. Automatic selection
uses at most e - 1 preference comparisons for e eligible candidates on a
successful assessment. No sorting, materialized candidate list or index
is required. Named comparison of independent signatures uses sequential
name lookup; its cost also depends on the number of requirements and
representation comparison. No universal latency or allocation claim is made.

## 9. Performance Qualification

Local Release benchmarks (MSVC 19.51.36260.0, GCC 16.2.1, Clang 22.1.8)
use separate timing/allocation executables, separate operation translation
units and disabled IPO. Preconstructed scopes have 1, 16, 256 or 1024
registrations. Fixed scenarios use one required native integer input and
one output. Scopes share one contribution ID with distinct versions.

The journal reports 102 timing series, 714 samples and 23,084,544 timed
operations excluding warmups. All 102 allocation series complete 102,000
operations with zero intercepted allocations, requested bytes or
deallocations; three positive controls pass.

Median ns/op for fixed scenarios:

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Exact comparison | 14.073 | 12.089 | 15.882 |
| Independent comparison | 51.053 | 30.684 | 42.539 |
| Reference structural binding | 28.221 | 23.585 | 15.105 |
| Create binding | 38.399 | 24.193 | 24.107 |
| Check binding | 28.999 | 22.891 | 19.287 |
| Assess mandatory property | 37.547 | 29.821 | 28.029 |

Median ns/op at 1024 candidates:

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Explicit hit | 8785.547 | 3980.271 | 3276.338 |
| Explicit miss | 3026.758 | 2096.131 | 1737.449 |
| Automatic unique | 5604.102 | 3313.549 | 3537.389 |
| Automatic without preference | 19691.992 | 13420.047 | 12172.930 |
| Automatic with preference | 20926.562 | 14767.566 | 13196.242 |
| Automatic all unavailable | 6176.367 | 3625.047 | 4249.494 |
| Automatic no match | 5603.516 | 4078.723 | 3302.588 |

The successful reference binding returns an equivalent borrowed pair on
the measured fixture, not an alternative public API or identical invalid
state precedence. Creation adds 10.178, 0.608 and 9.002 ns respectively.
The checked implementation is retained; no corrective optimization is
justified by these workloads alone.

Timing includes dispatch and result checks. Allocation instrumentation
observes intercepted ordinary C++ allocation/deallocation paths on the
current thread, not total process memory or arbitrary external callbacks.
No performance threshold, universal scaling or cross-environment claim
is established.

## 10. Functional and Instrumented Qualification

The local journals report 636 successful ordinary CTest executions,
including 24 installed SDK consumer executions. Task 036 adds or extends
47 behavioral groups according to the test design. These counters represent
executions across repeated configurations, not unique test targets.

The audit adds a 1024-entry resolution sequence with reversed order and
availability changes, explicit error precedence and propagation, and
invalid live borrowed declarations. All 12 targeted ordinary audit
executions pass.

| Instrumented configuration | Tests | CTest seconds |
| --- | ---: | ---: |
| MSVC ASan | 26/26 | 1.63 |
| GCC ASan / UBSan / LSan | 26/26 | 0.29 |
| Clang ASan / UBSan / LSan | 26/26 | 0.25 |

All 78 instrumented executions pass without reported sanitizer diagnostics.
The separate installed SDK consumer is not included in sanitizer runs.
This does not establish universal memory safety or thread safety.

## 11. Integrated Qualification

The local integrated build matrix completes 12 configurations:
six application-and-tests builds (MSVC, GCC and Clang Debug/Release),
two without tests, two without application and two library-only.
All eight tested configurations pass 360 CTest executions:

| Configuration | Tests passed |
| --- | ---: |
| MSVC Debug / Release | 48 / 48 |
| GCC Debug / Release | 50 / 50 |
| Clang Debug / Release | 50 / 50 |
| MSVC / GCC without application | 32 / 32 |

The four remaining configurations report zero tests. The total is
996 successful ordinary CTest executions for Task 036, including
32 installed SDK consumer executions, and 78 instrumented executions.
All 15 optional benchmark targets qualify for compilation on each
of the three toolchains.

The initial integrated packaging run reports five successful packaging
operations and eleven archives. All applicable profiles pass their
internal checks, with eight archive SDK consumers, 24 standalone
scenarios and six binary transfer checks. Regular file inventories are
5 for Runtime, 41 for SDK and 67 for Complete.

The following compressed sizes are the initial local qualification
snapshot, before final documentation corrections:

| Profile | MSVC (bytes) | GCC (bytes) | Clang (bytes) |
| --- | ---: | ---: | ---: |
| Runtime | 32777 | 22775 | 21172 |
| SDK | 120726 | 41233 | 40042 |
| Complete | 317456 | 198480 | 196284 |

The library-only SDK archives measure 120751 bytes (MSVC) and
41227 bytes (GCC) in that snapshot. SHA-256 values were emitted for
all eleven archives. These are reported local measurements, not
independent archive inspection or a reproducibility guarantee.
The Task 036 snapshot predates the final documentation update.
The published version at that point was 0.1.0.

## 12. Technical Decisions

| ID | Decision |
| --- | --- |
| RB-33-01 | Separate candidate discovery, compatibility assessment, resolution, binding, invocation and authority. Resolution selects a contribution; binding establishes a checked relationship between requested contract and selected contribution, not execution or a right to execute. Direct native mechanisms remain independent. |
| RB-33-02 | Request identifies actual borrowed ContractView (not just textual identity/version), optional contribution criteria reuse SContributionQuery, scoped candidate sources, explicit key for explicit selection. Do not invent global scope, automatic newest-version rule or mandatory catalog. |
| RB-33-03 | Reuse ECompatibility (Undetermined, Compatible, Adaptable, Incompatible) and compare full contract facets, with direction requested-to-offered. Same valid signature and same conditions/declarations associations establish the initial direct contract association only. Equal identity/version/signature metadata of independently defined contracts do not prove semantic equivalence; report unknown unless a mismatch is established. Different facets alone do not prove incompatibility. No validation callback execution during structural comparison. |
| RB-33-04 | Distinguish contract association, native representation compatibility and operational/mandatory guarantees. Validate live associations; use restrictive rules; unknown mandatory eligibility fails closed. Reuse existing property assessment rather than inventing authority. Same association is not readiness, verified behavior, trust or permission. Explicitly selected trusted assessment mechanisms may assess applicable requirements; errors propagate. Binding is not a blanket claim that future operational requirements are satisfied. |
| RB-33-05 | Availability is an explicit requirement for initial catalog-based selection: Available by default; Unknown and Unavailable excluded, never silently promoted. A direct structural binding outside a catalog is possible without availability metadata, but makes no readiness claim. No automatic activation, fallback after effects, or availability probing. |
| RB-33-06 | Explicit resolution by exact contribution ID and version within supplied scope, followed by the same eligibility checks as automatic resolution. No silent substitution. Catalog-free direct structural binding supports a caller-supplied contribution. |
| RB-33-07 | Automatic resolution evaluates a caller-supplied scope/candidate range, selects only eligible contributions; mandatory criteria precede preferences. Default selects the unique eligible candidate, not registration order or newest version. No global service, no forced vector copy or index in basic scanning. |
| RB-33-08 | Optional caller-defined preference policy ranks only eligible candidates; default no implicit preferences. Ties at best rank produce ambiguity; deterministic under equivalent input and deterministic policy. Explicit trusted preference/assessment code may run, never candidate business behavior; no implicit side-effect-free guarantee for arbitrary callbacks. Propagate policy errors rather than silently skipping. |
| RB-33-09 | Distinguish zero candidates, rejected/undetermined eligibility, ambiguous best candidates and invalid state. Reuse TResult/std::error_code and existing errors where appropriate; propose stable Ambiguous code appended without renumbering. Keep diagnostic assessment separate from final selection; no forced logging or large report allocation. Exact error mapping established with implementation. |
| RB-33-10 | Binding is immutable lightweight borrowed relationship holding requested contract and selected contribution by value of views, not catalog element pointers or owned metadata. Recheck associations where used; caller guarantees stable definitions and synchronization. Catalog removal or availability change does not itself revoke a retained borrowed relationship; no lifetime extension or authority token. Explicit re-resolution/reassessment as needed; effective revocation belongs to Task 039. |
| RB-33-11 | No implicit version compatibility, conversion or adaptation execution. Initial direct binding requires established direct contract association. Preserve Adaptable/Undetermined distinction and extension path for explicit adaptation using Task 033, with direction, policy and guarantees; independent contract equivalence, general conversion-plan binding and specialized binding mechanisms not claimed operational by Task 036. No raw pointer casting, unchecked compatibility assertion or automatic conversion search. |
| RB-33-12 | Qualify explicit/automatic selection, required criteria, ambiguous/no-match/error cases, deterministic preferences, direct binding, lifetime limits, SDK and extensible integration. Task 037 realizes dynamic callable invocation; Tasks 038–039 authority/delegation/revocation. Benchmarks and allocation checks for scanning and binding, sanitizer and contract audit, canonical docs and full integration per historical workflow. No premature 0.2.0 release or milestone qualification claim. |

## 13. Qualification Boundary

Task 036 establishes initial native resolution and direct structural
binding, not dynamic invocation, effective authority enforcement,
delegation, revocation or independent contract equivalence. General
adaptation and specialized binding mechanisms remain extension paths.
[Dynamic Invocation](dynamic-invocation.md) describes the initial Task 037
native invocation mechanisms. Tasks 038–039 address authority; Task 040 performs dynamic
foundation qualification. Binary reproducibility and final milestone
qualification remain separate. No premature 0.2.0 release is claimed.

## 14. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Fundamental Error Semantics](error-semantics.md)
- [Conversion and Compatibility](conversion-compatibility.md)
- [Dynamic Contracts](dynamic-contracts.md)
- [Contribution Registration and Discovery](contribution-discovery.md)
- [SDK Integration](sdk-integration.md)
