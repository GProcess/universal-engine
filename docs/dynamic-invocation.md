# Dynamic Invocation

## 1. Scope

Task 037 establishes checked synchronous native dynamic invocation,
owned named outputs and explicit composition. Direct native mechanisms
remain independent. The initial dynamic path admits only explicitly
trusted native operations with complete coverage and no declared
effects or authority requirements. It does not establish effective
authority or isolation. For operations with protected effects, see
[authority enforcement](authority-enforcement.md).

```mermaid
flowchart LR
    Scope["Optional candidate scope"] --> Resolve["Resolution"]
    Resolve --> Bind["Structural binding"]
    Direct["Caller-selected contribution"] --> Bind
    Bind --> Invoke["Checked invocation"]
    Endpoint["Explicit executable endpoint"] --> Invoke
    Host["Trusted per-call admission"] --> Invoke
    Invoke --> Output["Owned validated outputs"]
    Native["Independent direct native mechanisms"]
```

No global dispatcher, registry, scheduler, task object or runtime context
is required. Resolution and endpoint lookup are optional caller operations.

## 2. Public Interface

| Header | Responsibility |
| --- | --- |
| ue/invocation/InvocationEndpoint.hpp | InvocationOperation, InvocationEndpoint, FindInvocationEndpoint, InvocationAdmissionOperation and CheckInvocationAdmission |
| ue/invocation/InvocationOutputs.hpp | InvocationOutputs, InvocationOutputWriter and InvocationOutputBuilder |
| ue/invocation/Invocation.hpp | EInvocationPhase, SInvocationFailure, InvocationResult, InvocationPropertyAssessmentOperation, SInvocationPolicy and Invoke |

Existing contracts, bindings, representations, named argument views and
TResult are reused. The checked invocation result is a separate
std::expected specialization, not a change to the fundamental result type.

## 3. Executable Association

InvocationEndpoint associates an actual ContributionView with a non-null
InvocationOperation and optional borrowed ValueView state. Create checks
live associations; a contractless contribution is not executable through
this interface. The operation has signature:

```cpp
using InvocationOperation = TResult<void> (*)(information::ValueView,
                                              contract::ArgumentSequenceView,
                                              InvocationOutputWriter&);
```

State is read-only through the view, with checked native TryGet access.
This does not establish deep immutability. Stateless operations use an
empty ValueView. Endpoint copies borrow definitions, state and code.
CheckBinding validates both live associations and matches the actual
selected descriptor, signature, conditions and declarations by identity.
Equal textual identifiers or versions cannot substitute for these checks.

FindInvocationEndpoint searches a caller-supplied span for an exact
association. A unique match returns a copy; absence returns NotFound;
duplicate matches return Ambiguous. Invalid live associations are
propagated, including after provisional ambiguity. Association mismatch
is skipped. Lookup neither assesses availability nor runs a callback,
resolves alternatives, admits execution or allocates its own collection.

## 4. Admission and Mandatory Properties

```mermaid
flowchart TD
    Binding["Check binding and endpoint"] --> Coverage{"Complete coverage?"}
    Coverage -->|No| Reject["Refuse before behavior"]
    Coverage -->|Yes| Effects{"No declared effects or authority requirements?"}
    Effects -->|No| Reject
    Effects -->|Yes| Input["Check input structure"]
    Input --> Gate{"Explicit trusted host admission"}
    Gate -->|Denied or missing| Reject
    Gate -->|Accepted| Evidence{"Mandatory properties satisfied?"}
    Evidence -->|No or unknown| Reject
    Evidence -->|Yes| Before["Content validation and preconditions"]
```

CheckInvocationAdmission verifies the exact binding, complete effect and
authority coverage, absence of declared effect/authority properties and
pure input structure before calling the explicit host gate. It does not
run the business operation or property assessment. Missing admission
returns permission_denied; unsupported declaration coverage, effects or
authority requirements return operation_not_supported. Structural
errors and nonzero host errors propagate. A zero host error is invalid.

SInvocationPolicy supplies Admit, AssessProperty and Arguments.
Mandatory property assessment uses the actual endpoint, contract
descriptor, property and borrowed inputs. An absent assessor supplies no
evidence; insufficient mandatory evidence fails closed. Descriptive
properties do not require proof. Prior resolution evidence or admission
is not cached or promoted into authority. Admission and assessment
are trusted policies, not a sandbox or proof of harmlessness.

## 5. Checked Invocation and Outcomes

```mermaid
flowchart TD
    A["Admission"] --> P["MandatoryProperties"]
    P --> B["BeforeExecution"]
    B --> E["Execution: one call"]
    E --> W["OutputConstruction"]
    W --> V["AfterExecution"]
    V --> R["Publish owned outputs"]
    A -.-> F["Phase-aware failure"]
    P -.-> F
    B -.-> F
    E -.-> F
    W -.-> F
    V -.-> F
```

Invoke first performs admission and mandatory assessment, then
ValidateBefore. Only then is the callable entered once. The writer is
finalized on a successful callable return; required output structure
must be valid. ValidateAfter revalidates the current input and output
contents and evaluates postconditions before ownership is published.
Input views do not represent a snapshot. No implicit retries, fallback,
activation, conversion, re-resolution or continuous authorization.

| EInvocationPhase | Meaning | BehaviorCalled() |
| --- | --- | --- |
| Admission | Association, declarations, input structure or host refusal | false |
| MandatoryProperties | Missing evidence or assessment failure | false |
| BeforeExecution | Content validation or precondition failure | false |
| Execution | Error returned by the native operation | true |
| OutputConstruction | Sticky writer error or required output failure | true |
| AfterExecution | Input/output content or postcondition failure | true |

SInvocationFailure retains Phase and Error. Nonzero error codes are
preserved; zero-valued failure becomes InvalidState. A returned business
error takes precedence over a writer error. If the operation returns
success despite writer refusal, finalization refuses publication.
Exceptions propagate with RAII cleanup, rather than being converted to
fabricated outcomes. BehaviorCalled identifies entry, not actual effects
or rollback. No partial result is published.

## 6. Owned Outputs and Lifetime

```mermaid
flowchart LR
    Callable["Native callable"] --> Writer["Per-call writer"]
    Writer --> Values["Owned SemanticValue storage"]
    Writer --> Arguments["Named borrowed argument views"]
    Arguments --> Values
    Arguments -.-> Definitions["Stable canonical names and representations"]
    Values --> Native["Owned native payloads"]
    Writer --> Finish["Finish and structural validation"]
    Finish --> Result["Move-only InvocationOutputs"]
```

InvocationOutputWriter::Add consumes the supplied SemanticValue,
including on refusal. It rejects unknown or duplicate names, invalid
live definitions, mismatched representations and unavailable required
content validators. The canonical name is borrowed from the signature.
Add does not execute content validation or contract conditions.

The first construction error is sticky. On allocation failure during
vector insertion the incomplete addition is rolled back, the writer
retains not_enough_memory and the exception propagates. A callable
catching that exception cannot publish a successful partial result.
InvocationOutputBuilder owns the writer and finalizes it once; the
callable sees only the writer and cannot extract ownership. Finish
consumes stored values on success or failure, checks required output
structure and seals the writer. Optional outputs may be absent.

InvocationOutputs is move-constructible, noncopyable and nonassignable.
Arguments and Find return borrowed views from an lvalue owner; the
rvalue overloads are deleted. Native payload identity survives vector
growth and ownership transfer. The result owns native values, not the
definitions or any resources those values merely reference.
Definitions, code, input values, endpoint state and result views must
obey caller-managed lifetime and synchronization. Obtain fresh argument
views from the new owner after moving a result; do not retain views
beyond their owners or definitions. No automatic module pinning, thread
safety or deep ownership is claimed.

## 7. Resolution and Explicit Composition

```mermaid
flowchart TD
    Selection["Optional resolution and endpoint lookup"] --> A["Invoke A with explicit policy"]
    A --> Owner["Keep owned result A alive"]
    Owner --> Views["Borrow named output views"]
    Views --> B["Invoke B with its own policy"]
    B --> Result["Owned result B"]
```

The caller can resolve a contribution, create a binding, select an
endpoint and invoke it, or use an explicitly supplied endpoint directly.
Each call rechecks admission and mandatory properties. There is no
automatic substitution after refusal or implicit adaptation.

Example using existing checked bindings, endpoints and named input views:

```cpp
const auto first = ue::invocation::Invoke(
    firstBinding, firstEndpoint, inputs, firstPolicy);

if (!first)
{
    return EXIT_FAILURE;
}

const auto second = ue::invocation::Invoke(
    secondBinding, secondEndpoint, first->Arguments(), secondPolicy);

if (!second)
{
    return EXIT_FAILURE;
}
```

The example assumes exact compatible named representations and explicit
trusted policies. The first owner remains alive during the second call.
No cloning or conversion is performed by Invoke. The installed SDK
example exercises explicit forward/reverse duration conversion inside
two native callables, with automatic resolution and exact endpoint lookup.

## 8. Resource Costs

Observed x64 object layouts (bytes; alignment in bytes):

| Type | MSVC Debug | Other configurations | Alignment |
| --- | ---: | ---: | ---: |
| InvocationEndpoint | 64 | 64 | 8 |
| InvocationOutputs | 64 | 48 | 8 |
| InvocationOutputWriter | 96 | 80 | 8 |
| InvocationOutputBuilder | 96 | 80 | 8 |
| EInvocationPhase | 4 | 4 | 4 |
| SInvocationFailure | 24 | 24 | 8 |
| SInvocationPolicy | 24 | 24 | 8 |
| InvocationResult | 72 | 56 | 8 |

These are observed implementation layouts, not an ABI size guarantee.
Endpoint lookup uses constant auxiliary storage and a linear scan with
per-entry structural verification. Repeated invocation may reuse a
selected endpoint. Each owned result uses variable-arity storage.

## 9. Performance Qualification

Release builds, no IPO/LTO, separate operations/driver translation units.
Preconstructed fixtures, warm-up, seven timing samples per series,
independent allocation instrumentation with 1000 iterations per series.
Every operation result and batch checksum is verified.

| Fixed workload (median ns/op) | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Direct scalar | 3.265 | 1.530 | 1.933 |
| Direct payload | 40.128 | 10.834 | 2.296 |
| Direct callable and builder | 197.020 | 62.101 | 59.947 |
| Endpoint check | 50.815 | 30.707 | 33.430 |
| Admission accepted | 78.989 | 43.396 | 44.736 |
| Admission refused | 80.098 | 55.876 | 44.845 |
| Invocation without outputs | 172.177 | 101.942 | 87.411 |
| Invocation denied | 81.543 | 53.585 | 46.537 |
| Invocation without evidence | 85.249 | 55.467 | 52.038 |
| Invocation with owned output | 351.976 | 190.862 | 148.831 |
| Invalid output | 181.230 | 89.362 | 92.172 |
| Composition of two calls | 1049.973 | 359.186 | 291.488 |

| Scope | Workload (median ns/op) | MSVC | GCC | Clang |
| ---: | --- | ---: | ---: | ---: |
| 1 | Hit | 119.119 | 57.782 | 50.724 |
| 1 | Miss | 97.620 | 57.912 | 51.373 |
| 1 | Resolve, bind, find, invoke | 693.710 | 308.566 | 266.949 |
| 16 | Hit | 1170.923 | 575.831 | 495.600 |
| 16 | Miss | 1397.601 | 615.996 | 488.186 |
| 16 | Ambiguous | 1315.369 | 555.678 | 474.239 |
| 16 | Resolve, bind, find, invoke | 2345.285 | 854.814 | 749.177 |
| 256 | Hit | 19199.561 | 8555.646 | 7642.101 |
| 256 | Miss | 21457.715 | 8410.989 | 7580.573 |
| 256 | Ambiguous | 20897.021 | 8498.077 | 7346.325 |
| 256 | Resolve, bind, find, invoke | 23521.875 | 9815.617 | 8633.073 |
| 1024 | Hit | 80514.648 | 33297.260 | 32804.434 |
| 1024 | Miss | 71724.609 | 33087.051 | 29906.566 |
| 1024 | Ambiguous | 47224.023 | 33422.383 | 30160.895 |
| 1024 | Resolve, bind, find, invoke | 54947.852 | 36928.703 | 34119.334 |

81 timing series, 567 samples and 23,611,392 timed operations were
qualified, excluding warm-up. 81 allocation series and 81,000
iterations completed, with three positive instrumentation controls.

| Workload | Allocations/op | Requested bytes/op | Deallocations/op |
| --- | ---: | ---: | ---: |
| Scalar, check, admission, refusal, empty result and lookup | 0 | 0 | 0 |
| Direct payload (MSVC/GCC) | 1 | 4 | 1 |
| Direct payload (Clang) | 0 | 0 | 0 |
| Direct callable and builder | 3 | 68 | 3 |
| Checked owned output | 3 | 68 | 3 |
| Invalid output | 1 | 4 | 1 |
| Resolved invocation | 3 | 68 | 3 |
| Composition of two calls | 6 | 136 | 6 |

All intercepted allocations balance. The tested control mechanisms
add no intercepted allocations to the output-producing workload.
The zero Clang direct payload result is consistent with allocation
elision, not evidence of inline storage. Counts cover ordinary
intercepted new/delete and requested bytes, not allocator overhead,
peak memory or all allocation APIs. Timings include result checks and
destruction, use simple integer workloads without additional content
validators or conditions, and are not universal latency guarantees.
Scalar and direct builder baselines do not provide equivalent controls.
MSVC variability prevents additive comparisons of independent medians.
Retain the measured implementation; optimize only against actual
workloads and without weakening association checks.

## 10. Functional and Instrumented Qualification

Four functional increments and the contract audit establish 732
ordinary CTest executions, including 24 installed SDK executions,
and 43 regular behavioral groups before integrated qualification.
Six configurations passed the four invocation suites in the final
ordinary audit. MSVC ASan, GCC ASan/UBSan/leak detection and Clang
ASan/UBSan/leak detection each passed 30 suites, 90 in total.

Stress cases include 64 owned nonmovable outputs, native identity and
canonical names through vector growth, input content revalidation
after execution, and a 1024-entry endpoint scope with a retained copy.

The optional Release allocation failure audit runs separately from
sanitizers, with both BUILD_TESTING and UE_BUILD_BENCHMARKS enabled.
It uses the existing allocation tracker with a test-only injection
macro. Two required outputs establish six intercepted allocations
and 208 requested bytes per baseline on all three toolchains.

| Failure point | Allocation size (bytes) | Resources destroyed |
| --- | ---: | ---: |
| First payload | 8 | 0 |
| First values storage | 24 | 1 |
| First arguments storage | 40 | 1 |
| Second payload | 8 | 1 |
| Values storage growth | 48 | 2 |
| Arguments storage growth | 80 | 2 |

All 36 final injected failure cases pass: 24 propagated exceptions
and 12 caught writer failures, with sticky refusal, exactly one
recorded business entry, balanced tracked allocation/deallocation,
complete resource cleanup and no successful publication. An earlier
Clang counter observation failure was resolved by recording entry in
a separately compiled instrumentation function with IPO/LTO off.
The exact optimizer transformation was not established. No production
code or optimization flag was changed. Failed attempts and diagnostic
retries are not counted as additional qualification coverage.
These tests are not a complete memory-safety proof.

## 11. Integrated Qualification

All twelve ordinary build configurations complete successfully
with project warnings treated as errors. Eight configurations
execute tests; four configurations without test infrastructure
report empty test inventories.

| Configuration | Passed | CTest time (s) |
| --- | ---: | ---: |
| MSVC Debug | 52/52 | 7.95 |
| MSVC Release | 52/52 | 8.68 |
| GCC Debug | 54/54 | 5.43 |
| GCC Release | 54/54 | 7.04 |
| Clang Debug | 54/54 | 4.88 |
| Clang Release | 54/54 | 4.92 |
| MSVC without application | 36/36 | 7.80 |
| GCC without application | 36/36 | 6.80 |
| Total | 392/392 | 53.50 |

Task 037 completes 1124 ordinary CTest executions, including
32 installed SDK executions, 90 sanitizer executions and three
separate Release allocation failure audits. The 1217 successful
qualification executions exclude diagnostic retries and represent
repeated tests across stages and configurations, not unique tests.

All seventeen optional benchmark executable targets build
successfully with each of the three compilers, for 51 target
build qualifications. This regression step does not repeat
benchmark measurements. The separate allocation failure audit
has already been qualified on all three toolchains.

### Distribution Qualification

The Runtime, SDK and Complete profiles contain 5, 44 and 71
regular files respectively. All eleven distribution archives
complete their packaging qualification.

| Compiler | Runtime (bytes) | SDK (bytes) | Complete (bytes) |
| --- | ---: | ---: | ---: |
| MSVC | 32777 | 127892 | 334161 |
| GCC | 22772 | 45959 | 211417 |
| Clang | 21175 | 44748 | 209262 |

The library-only configurations produce additional SDK archives
of 127913 bytes with MSVC and 45944 bytes with GCC.
The eleven archives total 1224020 bytes.

The packaging process reports eleven generated SHA-256 checksums,
twenty-four successful standalone scenarios, eight successful
archive SDK consumers, eight SDK version validations and six
verified binary transfers.

Archive sizes describe the initial local qualification snapshot
before final documentation completion. The final candidate archives
will include the completed report. These results do not establish
independent archive inspection, authenticity, deterministic archive
sizes or reproducible binary output across environments.

The development archives measured here carried version 0.1.0.
These observations concern that snapshot. See the [roadmap](roadmap.md)
for current release status.

### Documentation Qualification

The Round 34 decision inventory contains all twelve expected
technical decisions. Project documentation contains 96 Mermaid
diagram blocks, including five introduced by Task 037.

Diagram inventory verification does not establish successful
graphical rendering. Source formatting and Git whitespace
validation complete successfully.

## 12. Technical Decisions

| ID | Decision |
| --- | --- |
| DI-34-01 | Initial native synchronous dynamic invocation in the calling thread, exactly one attempted business call after applicable gates, no mandatory dispatcher, scheduler, task object or global context. Direct native invocation remains independent; asynchronous, remote and isolated execution are later mechanisms. |
| DI-34-02 | Separate executable endpoint association from structural ContributionBinding. A checked immutable borrowed endpoint explicitly associates a valid ContributionView with a non-null native operation; the invocation must match the exact selected contribution descriptor and contract associations, not merely matching textual IDs/versions or compatible signatures. No mandatory registry, lookup or implicit implementation substitution. |
| DI-34-03 | Use a small native function pointer with explicit arguments and optional borrowed typed state via existing ValueView (checked TryGet), not std::function ownership, unchecked void* or an obligatory virtual base. Stateless operations need no state. State, executable code and definitions must remain alive/stable and externally synchronized; no ownership, module pinning or deep immutability claim. |
| DI-34-04 | Reuse ArgumentSequenceView/SNamedArgument and SemanticValueView for read-only borrowed named input; exact existing native representation associations, no implicit conversion, clone, positional guessing, defaults or serialization. Reuse SArgumentValidationPolicy; required content validation remains explicit. Input lifetime/synchronization remain caller obligations. |
| DI-34-05 | Initial general dynamic path is confined to explicitly trusted native operations with Complete empty effect and authority-requirement declarations plus explicit per-call trusted host admission, no default allow. Missing/partial coverage, declared effects or authority requirements are refused by this initial path; declarations alone do not prove harmlessness. The host gate sees the actual bound endpoint and request, precedes any contract/content/property/business callback (after pure structural checks), and may refuse. No untrusted code, protected-effect execution or invented authority token; existing native protected access remains intact. Task 038 introduces effective generalized authority. This is a conservative execution-admission boundary, not a sandbox or proof of authorization. |
| DI-34-06 | Reassess applicable mandatory contract properties for the actual contribution at invocation through explicitly supplied trusted evidence/policy, independently of admission. Unknown or insufficient evidence fails closed. Reuse Task 034/036 assessment semantics. Structural binding, prior selection and reported enforcement are not effective authority. No cached admission or property satisfaction. |
| DI-34-07 | Initial dynamic outputs own their values using existing move-only SemanticValue, with checked named output construction and canonical contract names borrowed from stable definitions. Variable arity owned container, empty result allocation-free at container level, no mandatory copy of payloads, no implicit cloning. Borrowed outputs or caller-provided specialized storage are future options; ordinary direct native path remains available without owning allocation. Output object ownership does not imply ownership of all referenced resources. |
| DI-34-08 | Use a checked per-call output writer/builder, accepting move-only named semantic values; reject unknown, duplicate, invalid or mismatched output and retain first writer failure so ignoring it cannot produce success. Required outputs verified on completion. No successful publication of partial/unvalidated output; on refusal, failure or exception destroy locally owned values by RAII. Borrowed output views only while owners/definitions live; no rollback of external effects. |
| DI-34-09 | Checked processing order: live binding and exact endpoint, conservative declaration coverage, pure input structure and request checks, explicit host admission, mandatory property assessment, ValidateBefore, one business call, writer/status validation, ValidateAfter, then publish owned output. No automatic retries/fallback, implicit adaptation, re-resolution, activation or reauthorization claim. ValidateAfter observes current values; no snapshot or continuous guarantee. |
| DI-34-10 | Preserve TResult/std::error_code at callbacks and existing APIs; propose a small specialized synchronous invocation result (std::expected<owned outputs, phase-aware failure>) retaining original nonzero error and phase sufficient to distinguish rejection before business call from failure during/after execution. Invalid zero failure rejected as invalid state. Trusted callback exceptions propagate as in prior contracts with RAII cleanup; no silent catch-all or fabricated effect status. Failure is not proof of no effects; no partial-result/rollback claim. |
| DI-34-11 | No mandatory execution context, cancellation, deadline, scheduler or generalized lifecycle object in initial synchronous path. Admission and assessment policies and optional endpoint state are explicitly scoped; no implicit privilege propagation or retained views by the invocation mechanism. No bounded-time, thread-safety, recursion/reentrancy safety or unload guarantee; applicable lifetime and synchronization contracts remain required. Specialized execution models belong to later tasks. |
| DI-34-12 | Qualify exact executable association, admission/refusal ordering, mandatory evidence, empty/multiple/optional/move-only outputs, invalid arguments/results, exceptions and cleanup, postconditions, direct and resolved invocation, explicit composition via caller-owned results, installed SDK, performance and allocation baselines, sanitizers and full documentation/distribution. No protected operations in initial dynamic demonstrations; existing native mechanisms preserved. No new dependency or premature 0.2.0 release; Task 038/039 authority and Task 040 milestone consolidation remain separate. |

## 13. Qualification Boundary

Task 037 does not implement effective generalized authority, delegation,
revocation, untrusted execution, remote or asynchronous invocation,
automatic adaptation, cancellation, deadlines or a global scheduler.
Existing direct native protected-access mechanisms are unchanged.
Task 038 adds a distinct mediated protected invocation path; see
[Authority Enforcement](authority-enforcement.md). Task 039 extends it with
[Delegation, Restriction and Revocation](delegation-restriction-revocation.md).
Task 040 records the [integrated M03 qualification](dynamic-foundation-qualification.md).
The Task 037 results alone do not establish binary reproducibility.

## 14. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Native Behavior and Invocation](native-behavior.md)
- [Dynamic Contracts](dynamic-contracts.md)
- [Resolution and Binding](resolution-binding.md)
- [SDK Integration](sdk-integration.md)

## Installed public declaration reference

Endpoints borrow the exact contribution, native callback and optional state.
Creation and binding are structural, not admission. Lookup refuses ambiguity
and missing matches. Native invocation requires complete empty effect and
authority declarations, structural input checks and positive admission;
protected invocation instead requires the exact effect mapping and current
authority. Output writers consume submitted values even on refusal and retain
their first construction failure; only the builder finalizes structural output
validation. The returned owner borrows canonical names and representations, and
its rvalue view access is deleted. Trusted callbacks may throw. A failure phase
distinguishes behavior entry from admission, but does not prove rollback.
ProtectedEffectAccess is scoped to the synchronous call and retains failure; it
cannot issue authority or be retained.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### InvocationEndpoint.hpp

Include `ue/invocation/InvocationEndpoint.hpp`; namespace `ue::invocation`.

- `using InvocationOperation = TResult<void> (*)(information::ValueView, contract::ArgumentSequenceView, InvocationOutputWriter&);`

**class InvocationEndpoint final**

- `InvocationEndpoint(const InvocationEndpoint&) noexcept = default;`
- `InvocationEndpoint(InvocationEndpoint&&) noexcept = default;`
- `InvocationEndpoint& operator=(const InvocationEndpoint&) = delete;`
- `InvocationEndpoint& operator=(InvocationEndpoint&&) = delete;`
- `[[nodiscard]] static TResult<InvocationEndpoint> Create(contributions::ContributionView contribution, InvocationOperation operation, information::ValueView state = {}) noexcept;`
- `[[nodiscard]] contributions::ContributionView Contribution() const noexcept;`
- `[[nodiscard]] InvocationOperation Operation() const noexcept;`
- `[[nodiscard]] information::ValueView State() const noexcept;`
- `[[nodiscard]] TResult<void> CheckAssociations() const noexcept;`
- `[[nodiscard]] TResult<void> CheckBinding(const contributions::ContributionBinding& binding) const noexcept;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline TResult<InvocationEndpoint> FindInvocationEndpoint(const contributions::ContributionBinding& binding, std::span<const InvocationEndpoint> endpoints) noexcept;`
- `using InvocationAdmissionOperation = TResult<void> (*)(const contributions::ContributionBinding&, const InvocationEndpoint&, contract::ArgumentSequenceView, contract::SArgumentValidationPolicy);`
- `[[nodiscard]] inline TResult<void> CheckInvocationAdmission( const contributions::ContributionBinding& binding, const InvocationEndpoint& endpoint, contract::ArgumentSequenceView inputs, InvocationAdmissionOperation admit = nullptr, contract::SArgumentValidationPolicy policy = {});`

### InvocationOutputs.hpp

Include `ue/invocation/InvocationOutputs.hpp`; namespace `ue::invocation`.


**class InvocationOutputs final**

- `InvocationOutputs(const InvocationOutputs&) = delete;`
- `InvocationOutputs& operator=(const InvocationOutputs&) = delete;`
- `InvocationOutputs(InvocationOutputs&& other) noexcept;`
- `InvocationOutputs& operator=(InvocationOutputs&&) = delete;`
- `[[nodiscard]] contract::ArgumentSequenceView Arguments() const& noexcept;`
- `contract::ArgumentSequenceView Arguments() const&& = delete;`
- `[[nodiscard]] const contract::SNamedArgument* Find(std::string_view name) const& noexcept;`
- `const contract::SNamedArgument* Find(std::string_view) const&& = delete;`

**class InvocationOutputWriter final**

- `InvocationOutputWriter(const InvocationOutputWriter&) = delete;`
- `InvocationOutputWriter(InvocationOutputWriter&&) = delete;`
- `InvocationOutputWriter& operator=(const InvocationOutputWriter&) = delete;`
- `InvocationOutputWriter& operator=(InvocationOutputWriter&&) = delete;`
- `[[nodiscard]] TResult<void> Add(std::string_view name, information::SemanticValue value);`

**class InvocationOutputBuilder final**

- `explicit InvocationOutputBuilder( std::reference_wrapper<const contract::ContractSignature> signature, contract::SArgumentValidationPolicy policy = {}) noexcept;`
- `InvocationOutputBuilder(const InvocationOutputBuilder&) = delete;`
- `InvocationOutputBuilder(InvocationOutputBuilder&&) = delete;`
- `InvocationOutputBuilder& operator=(const InvocationOutputBuilder&) = delete;`
- `InvocationOutputBuilder& operator=(InvocationOutputBuilder&&) = delete;`
- `[[nodiscard]] InvocationOutputWriter& Writer() & noexcept;`
- `InvocationOutputWriter& Writer() && = delete;`
- `[[nodiscard]] TResult<InvocationOutputs> Finish() & noexcept;`
- `TResult<InvocationOutputs> Finish() && = delete;`

### Invocation.hpp

Include `ue/invocation/Invocation.hpp`; namespace `ue::invocation`.

- `enum class EInvocationPhase { Admission, MandatoryProperties, BeforeExecution, Execution, OutputConstruction, AfterExecution };`

**struct SInvocationFailure**

- `EInvocationPhase Phase;`
- `std::error_code Error;`
- `[[nodiscard]] bool BehaviorCalled() const noexcept;`

**Namespace declarations (continued)**

- `using InvocationResult = std::expected<InvocationOutputs, SInvocationFailure>;`
- `using InvocationPropertyAssessmentOperation = TResult<contract::SPropertyAssessment> (*)( const InvocationEndpoint&, const contract::ContractDescriptor&, const contract::ContractProperty&, contract::ArgumentSequenceView);`

**struct SInvocationPolicy**

- `InvocationAdmissionOperation Admit = nullptr;`
- `InvocationPropertyAssessmentOperation AssessProperty = nullptr;`
- `contract::SArgumentValidationPolicy Arguments = {};`

**Namespace declarations (continued)**

- `[[nodiscard]] inline InvocationResult Invoke(const contributions::ContributionBinding& binding, const InvocationEndpoint& endpoint, contract::ArgumentSequenceView inputs, SInvocationPolicy policy = {});`

### ProtectedInvocation.hpp

Include `ue/invocation/ProtectedInvocation.hpp`; namespace `ue::invocation`.

- `using ProtectedInvocationOperation = TResult<void> (*)(information::ValueView, contract::ArgumentSequenceView, ProtectedEffectAccess&, InvocationOutputWriter&);`

**class ProtectedInvocationEndpoint final**

- `ProtectedInvocationEndpoint(const ProtectedInvocationEndpoint&) noexcept = default;`
- `ProtectedInvocationEndpoint(ProtectedInvocationEndpoint&&) noexcept = default;`
- `ProtectedInvocationEndpoint& operator=(const ProtectedInvocationEndpoint&) = delete;`
- `ProtectedInvocationEndpoint& operator=(ProtectedInvocationEndpoint&&) = delete;`
- `[[nodiscard]] static TResult<ProtectedInvocationEndpoint> Create(authority::EffectBindings effects, ProtectedInvocationOperation operation, information::ValueView state = {}) noexcept;`
- `[[nodiscard]] const authority::EffectBindings& Effects() const& noexcept;`
- `const authority::EffectBindings& Effects() const&& = delete;`
- `[[nodiscard]] ProtectedInvocationOperation Operation() const noexcept;`
- `[[nodiscard]] information::ValueView State() const noexcept;`

**Namespace declarations (continued)**

- `using ProtectedInvocationAdmissionOperation = TResult<void> (*)(const contributions::ContributionBinding&, const ProtectedInvocationEndpoint&, contract::ArgumentSequenceView, authority::AuthorityScopeView, contract::SArgumentValidationPolicy);`
- `using ProtectedInvocationPropertyAssessmentOperation = TResult<contract::SPropertyAssessment> (*)(const ProtectedInvocationEndpoint&, const contract::ContractDescriptor&, const contract::ContractProperty&, contract::ArgumentSequenceView);`

**struct SProtectedInvocationPolicy**

- `ProtectedInvocationAdmissionOperation Admit = nullptr;`
- `ProtectedInvocationPropertyAssessmentOperation AssessProperty = nullptr;`
- `contract::SArgumentValidationPolicy Arguments = {};`

**class ProtectedEffectAccess final**

- `ProtectedEffectAccess(const ProtectedEffectAccess&) = delete;`
- `ProtectedEffectAccess(ProtectedEffectAccess&&) = delete;`
- `ProtectedEffectAccess& operator=(const ProtectedEffectAccess&) = delete;`
- `ProtectedEffectAccess& operator=(ProtectedEffectAccess&&) = delete;`
- `[[nodiscard]] TResult<void> Perform(const authority::ProtectedOperation& operation, information::ValueView request, information::MutableValueView response);`

**Namespace declarations (continued)**

- `[[nodiscard]] inline InvocationResult InvokeProtected(const contributions::ContributionBinding& binding, const ProtectedInvocationEndpoint& endpoint, contract::ArgumentSequenceView inputs, authority::AuthorityScopeView scope, SProtectedInvocationPolicy policy = {});`
