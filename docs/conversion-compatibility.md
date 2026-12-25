# Conversion and Compatibility

## 1. Purpose

Task 033 establishes the initial native compatibility,
conversion and conversion composition mechanisms.

The implementation allows consumers to define and execute
custom conversions without modifying engine production code.

Compatibility assessment, conversion declarations,
execution policies and actual conversion outcomes remain
distinct responsibilities.

No mandatory registry, global conversion graph or
third-party dependency is introduced.

## 2. Public Interface

| Header | Responsibility |
| --- | --- |
| ue/information/Compatibility.hpp | Representation comparison and compatibility states |
| ue/information/ConversionDescriptor.hpp | Versioned conversion definitions and declared guarantees |
| ue/information/ConversionPolicy.hpp | Explicit conversion requirements |
| ue/information/NativeConversion.hpp | Checked native conversion and conditional assessment |
| ue/information/ConversionChain.hpp | Explicit conversion path assessment and composition |

Identity.hpp additionally provides ConversionId through
the existing canonical identity mechanism.

All new conversion mechanisms reuse the native and semantic
information foundations established by Tasks 031 and 032.

Native-only consumers remain independently supported.

### Installed public declarations

All declarations below are in ue::information. The conversion
identity type is documented in [Semantic Types and Representation
Extension](representation-extension.md).

#### Comparison

Include `ue/information/Compatibility.hpp`. ECompatibility has
Undetermined, Compatible, Adaptable and Incompatible states.
SRepresentationComparison is an aggregate with five bool fields:
SameAssociation, SemanticIdentityMatches, SemanticVersionMatches,
RepresentationIdentityMatches and RepresentationVersionMatches;
all default to false. NativeCompatibility and DirectCompatibility
are ECompatibility fields, both defaulting to Undetermined.

| Operation | Exact inputs and outcome |
| --- | --- |
| SRepresentationComparison::HasMatchingMetadata | const noexcept bool; conjunction of the four semantic and representation identity/version flags. |
| VersionsEqual | Two SVersion values; constexpr noexcept bool comparing all three numeric components. |
| CompareRepresentations | Two const NativeRepresentation references; noexcept TResult<SRepresentationComparison>. Invalid native type information is invalid_argument. |

Direct compatibility is established only for the same valid
association; different native types are incompatible. Equal native
types on distinct associations leave direct compatibility undetermined,
even with identical metadata. Comparison never calls a conversion or
validator and does not establish a grant.

#### Definitions, guarantees and policy

Include `ue/information/ConversionDescriptor.hpp`. The two independent
enumerations and the aggregate are:

| Declaration | Values or members |
| --- | --- |
| EConversionPreservation | Undetermined, Lossless, Lossy, Conditional |
| EConversionReversibility | Undetermined, Reversible, Irreversible, Conditional |
| SConversionGuarantees | Preservation and Reversibility, each defaulting to Undetermined. constexpr noexcept IsValid accepts only named enumeration values; it does not prove a guarantee. |

ConversionDescriptor owns its ConversionId, version and guarantee
declarations, and borrows the exact source and target associations.
It is copy constructible, move constructible noexcept, not default
constructible or assignable.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | ConversionId and SVersion by value, const NativeRepresentation reference wrappers for source/target, optional guarantees (default both Undetermined); TResult<ConversionDescriptor>. Absent ID/association or invalid guarantee is invalid_argument. |
| HasValue | noexcept bool observing ID presence, not a fresh endpoint check. |
| Id | noexcept borrowed const ConversionId& on const lvalues; const rvalue overload deleted. |
| Version, Guarantees | noexcept value results of SVersion and SConversionGuarantees. |
| Source, Target | noexcept pointers to borrowed const NativeRepresentation, null when descriptor is absent. |
| MatchesEndpoints | Const source/target references; noexcept bool requiring live definitions and exact addresses. |

All borrowed definitions must remain alive and stable. Declaration
copying or moving does not retarget a conversion or infer compatibility.

Include `ue/information/ConversionPolicy.hpp`. SConversionPolicy is
an aggregate with four bool fields, all false by default:

| Field | Requirement when true |
| --- | --- |
| AllowLossy | Permits a declared or assessed lossy conversion; does not admit undetermined preservation. |
| RequireReversible | Requires a reversible guarantee, including assessment when conditional. |
| RequireSourceValidation | Requires an available source validator. |
| RequireTargetValidation | Requires an available target validator. |

Available source and target validators execute during conversion even
when their requirement flags are false. Policy is not authority.

#### Checked native conversion

Include `ue/information/NativeConversion.hpp`. NativeConversion owns
its ConversionDescriptor and stores fixed trusted callback associations.
It is copy constructible, move constructible noexcept, not default
constructible or assignable.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | Static template over compatible native SourceType, TargetType and a converter function reference TResult<Value>(const SourceType&); takes ConversionDescriptor by value; returns TResult<NativeConversion>. Target must be non-array and nothrow destructible. |
| CreateAssessed | Same template plus assessor function reference TResult<SConversionGuarantees>(const SourceType&); requires at least one declared conditional guarantee dimension. |
| HasValue | noexcept bool observing descriptor presence. |
| CanAssess | noexcept bool observing descriptor presence and assessor availability. |
| Descriptor | noexcept const ConversionDescriptor& on const lvalues; const rvalue overload deleted. |
| CheckRequirements | Const noexcept TResult<void> with optional SConversionPolicy; checks endpoint presence, supported guarantees and required validator availability without calling callbacks. |
| Convert | Const TResult<SemanticValue> from SemanticValueView and optional SConversionPolicy; produces owned native output with the exact target association. |

Creation checks exact descriptor endpoint native types; it does not
execute a converter or assessor. Creation mismatch or nonconditional
CreateAssessed input is invalid_argument. CheckRequirements reports
InvalidState for absent conversion/endpoint and operation_not_supported
for unsupported guarantees or missing required validators. Conditional
preservation needs assessment; conditional reversibility needs
assessment when reversibility is required.

Convert checks current endpoint presence, exact source association and
native type before policy and callback execution. It validates source
content when possible, evaluates needed conditional guarantees before
conversion, checks the assessed enum values and resolved policy, calls
the converter once, binds the returned owned Value to the exact target
and validates target content when possible. A mismatched source or
invalid assessed enum is invalid_argument; other explicit errors
propagate. A failed result publishes no SemanticValue. A native
callback may have effects or throw; failure is not rollback and Convert
is not noexcept. No automatic retry or inverse operation is provided.

#### Explicit conversion paths

Include `ue/information/ConversionChain.hpp`. ConversionPathView is
a span of const reference_wrapper<const NativeConversion> elements.

| Public function | Inputs and outcome |
| --- | --- |
| AssessConversionPath | Const source/target associations, borrowed ConversionPathView and optional SConversionPolicy; noexcept TResult<ECompatibility>. Empty path is Undetermined; a valid nonempty path satisfying all preliminary requirements is Adaptable. |
| ConvertChain | SemanticValueView, const target association, borrowed path and optional policy; TResult<SemanticValue>. Requires a nonempty exact path and live matching source. |

Path assessment rejects absent endpoints, broken exact association
continuity or wrong final endpoint; it checks every conversion's
requirements before any converter can run. ConvertChain executes each
step once in order and owns intermediate values, releasing replaced
intermediates under their normal lifetime contract. It stops on the
first failure. No new final value is published on failure, but earlier
trusted callbacks need not be reversible. No graph search, implicit
conversion, path discovery or automatic synchronization is introduced.
Keep the path, conversion owners, endpoint associations and callback
implementations alive and stable.

## 3. Compatibility Model

Compatibility is multidimensional.

Relevant dimensions include native, semantic,
representation, version, operational and security
compatibility.

These dimensions must not be reduced to unconditional
identity equality.

The initial implementation focuses on exact native
type compatibility and direct representation compatibility.

### Compatibility States

| State | Meaning |
| --- | --- |
| Undetermined | Available information does not establish compatibility |
| Compatible | Applicable direct compatibility requirements are established |
| Adaptable | An explicitly selected adaptation path satisfies preliminary requirements |
| Incompatible | An incompatibility is established for the evaluated interaction |

Undetermined is the default state.

A missing known conversion does not establish that
conversion is universally impossible.

Compatibility does not establish authority.

## 4. Representation Comparison

CompareRepresentations evaluates two valid native
representation associations.

```mermaid
flowchart TD
    Source["Source association"]
    Target["Target association"]
    Compare["CompareRepresentations"]
    Identity["Association identity"]
    Metadata["Versioned metadata equality"]
    Native["Exact native type equality"]
    Result["Representation comparison"]

    Source --> Compare
    Target --> Compare
    Compare --> Identity
    Compare --> Metadata
    Compare --> Native
    Identity --> Result
    Metadata --> Result
    Native --> Result
```

SRepresentationComparison retains separate results for:

- Exact association instance identity.
- Semantic identity equality.
- Semantic version equality.
- Representation identity equality.
- Representation version equality.
- Native compatibility.
- Direct representation compatibility.

VersionsEqual compares the three numeric components
of SVersion without inferring version compatibility.

HasMatchingMetadata reports equality of the four
semantic and representation metadata properties.

### Initial Direct Compatibility Rules

| Association condition | Native compatibility | Direct compatibility |
| --- | --- | --- |
| Same valid instance | Compatible | Compatible |
| Distinct instances with equal native types | Compatible | Undetermined |
| Different native types | Incompatible | Incompatible |
| Invalid association | Error | Error |

Independent definitions may declare identical metadata
while implementing different content constraints.

Metadata equality therefore does not establish
contract equivalence.

Even an independent copy of an association remains
a distinct association instance.

Native type comparison uses exact compatible C++ RTTI.

Array types retain their dimensions and are not
implicitly converted into pointers.

Direct compatibility does not imply content validity,
semantic equivalence between independent definitions
or authorization.

Comparison executes no provider callback and does
not access native object content.

The returned comparison is an independent snapshot.

## 5. Conversion Identity and Definition

ConversionId is distinct from SemanticTypeId
and RepresentationId.

It reuses the canonical qualified textual identity
grammar established in Task 032.

ConversionDescriptor owns:

- A conversion identity.
- An independent conversion version.
- Declared preservation and reversibility guarantees.

It borrows two native representation associations
as its ordered source and target endpoints.

```mermaid
flowchart TD
    Descriptor["ConversionDescriptor"]
    Identity["Owned ConversionId"]
    Version["Independent version"]
    Guarantees["Owned guarantees"]
    Source["Borrowed source association"]
    Target["Borrowed target association"]

    Descriptor --> Identity
    Descriptor --> Version
    Descriptor --> Guarantees
    Descriptor -->|"Source"| Source
    Descriptor -->|"Target"| Target
```

Conversion definitions are copy constructible and
move constructible, but not assignable.

Creation rejects empty identities, invalid endpoints
and unrecognized guarantee enumerators.

Version 0.0.0 is a valid explicit version.

Moved-from definitions expose no source or target.

The HasValue operation reports descriptor state,
not the lifetime of borrowed endpoints.

Endpoints are selected explicitly.

Matching textual identities and versions do not permit
automatic substitution of independent associations.

MatchesEndpoints verifies exact ordered endpoint instances.

Conversion definitions may connect different semantic
types, different representations of the same semantic
type or the same association.

A declared cross-semantic conversion is an explicit
provider-defined relation, not inferred semantic equivalence.

Multiple conversions between the same endpoints may coexist.

Definitions alone do not provide executable operations.

## 6. Conversion Guarantees

Preservation and reversibility are independent dimensions.

### Preservation

| State | Meaning |
| --- | --- |
| Undetermined | Preservation guarantee is not established |
| Lossless | Information is preserved according to the declared contract |
| Lossy | The contract permits information loss |
| Conditional | Preservation depends on evaluated conditions |

### Reversibility

| State | Meaning |
| --- | --- |
| Undetermined | Reconstruction guarantee is not established |
| Reversible | Reconstruction is declared possible within the applicable contract |
| Irreversible | Reconstruction is not guaranteed for all successful inputs |
| Conditional | Reconstruction depends on evaluated conditions |

Both dimensions default to Undetermined.

A successful lossless conversion may still reject inputs
outside its supported domain.

Losslessness is defined by the applicable information
contract, not necessarily native bitwise identity.

Reversibility does not establish that an inverse
conversion operation has been registered or is available.

SConversionGuarantees validates recognized enumerators.

Structural validation does not prove provider claims.

## 7. Native Conversion

NativeConversion owns its ConversionDescriptor
and an erased conversion function pointer.

The Create factory accepts explicit source and
target native types and a typed function reference.

The native converter returns TResult<Value>.

This allows direct construction of owned native results,
including non-copyable and non-movable object types
supported by Value.

```mermaid
flowchart TD
    Source["SemanticValueView"]
    Adapter["Checked typed adapter"]
    Converter["Provider-defined converter"]
    Native["Owned Value"]
    Binding["Checked target binding"]
    Target["Owned SemanticValue"]

    Source --> Adapter
    Adapter --> Converter
    Converter --> Native
    Native --> Binding
    Binding --> Target
```

Factory construction verifies the native types of
both endpoints against the declared template arguments.

The source is borrowed in read-only form.

The conversion operation does not consume source ownership.

The generated adapter performs checked native access
before calling the provider function.

The produced Value is checked against the exact
target association before being returned.

Incorrect or empty native outputs are rejected.

The provider's native cloning policy is preserved.

The erased callback requires no additional dynamically
allocated callback storage.

Stateful, asynchronous, external and generalized
non-native conversion mechanisms remain subsequent
extension requirements.

## 8. Conversion Policies

SConversionPolicy expresses requirements for an
individual conversion or explicit conversion chain.

| Property | Default |
| --- | --- |
| AllowLossy | false |
| RequireReversible | false |
| RequireSourceValidation | false |
| RequireTargetValidation | false |

Preservation is restrictive by default.

| Applicable preservation | Default policy | AllowLossy |
| --- | --- | --- |
| Lossless | Accepted | Accepted |
| Lossy | Rejected | Accepted |
| Conditional | Assessment required | Assessment required |
| Undetermined | Rejected | Rejected |

Accepting declared loss does not accept an unknown
preservation guarantee.

Reversibility is an independent optional requirement.

When required, reversibility must be declared or
conditionally assessed as Reversible.

Available content validators are always executed
during conversion.

The validation requirement flags additionally require
the corresponding validators to be available.

No policy option silently disables an available validator.

CheckRequirements verifies declarative requirements
and operation availability without executing provider
callbacks or inspecting value content.

The initial policy structure does not implement a
general hierarchy of mandatory contextual constraints.

Future invocation mechanisms must preserve applicable
higher-level requirements.

## 9. Conditional Guarantee Assessment

CreateAssessed adds a typed assessment operation
to a native conversion.

The assessor receives a checked const native reference
and returns TResult<SConversionGuarantees>.

Its erased function pointer is stored independently
of the conversion operation.

An assessor is accepted only when at least one
declared guarantee dimension is Conditional.

CanAssess reports availability of the operation.

Assessment occurs when preservation is conditional
or when conditional reversibility is required.

Unrequired conditional reversibility does not
independently trigger assessment.

Only dimensions declared Conditional may be resolved
by assessment.

Unconditional declarations cannot be overridden
by the assessor.

Invalid assessment enumerators are rejected.

An unresolved mandatory guarantee is rejected.

Assessment outcomes are not cached.

The provider must ensure that assessed guarantees
remain applicable to the value actually converted.

Read-only native access does not prevent mutation
through mutable members, external references or
other observable provider effects.

## 10. Conversion Execution Order

```mermaid
flowchart TD
    Start["Convert"]
    Structural["Check source binding and endpoint state"]
    Requirements["Check declared requirements"]
    ValidateSource["Validate source if available"]
    Assess{"Assessment required?"}
    Evaluate["Evaluate conditional guarantees"]
    Policy["Check evaluated guarantees"]
    Execute["Execute native converter"]
    Bind["Bind checked native result"]
    ValidateTarget["Validate target if available"]
    Success["Return owned SemanticValue"]
    Failure["Return failure or propagate exception"]

    Start --> Structural
    Structural --> Requirements
    Requirements --> ValidateSource
    ValidateSource --> Assess
    Assess -->|"Yes"| Evaluate
    Evaluate --> Policy
    Policy --> Execute
    Assess -->|"No"| Execute
    Execute --> Bind
    Bind --> ValidateTarget
    ValidateTarget --> Success

    Structural -.-> Failure
    Requirements -.-> Failure
    ValidateSource -.-> Failure
    Evaluate -.-> Failure
    Policy -.-> Failure
    Execute -.-> Failure
    Bind -.-> Failure
    ValidateTarget -.-> Failure
```

Structural and declarative checks precede provider
execution.

Missing mandatory validators are rejected before
any applicable validator, assessor or converter is called.

Source validation precedes conditional assessment.

Conditional policy rejection prevents conversion.

Target validation occurs after successful native
result binding.

A rejected target is destroyed through RAII.

No successful result is returned when an applicable
validation or required guarantee fails.

## 11. Explicit Conversion Paths

ConversionPathView is a non-owning span of references
to existing NativeConversion instances.

The caller supplies the path storage and selects
the ordered conversion operations.

No arbitrary maximum path length is imposed by
the primitive.

AssessConversionPath checks:

- Valid source and target associations.
- Valid conversion instances.
- Exact adjacency of consecutive endpoints.
- The final requested target association.
- Declarative requirements for every selected step.

The complete topology is checked before policy
requirements are evaluated.

No provider callback is executed by path assessment.

An empty path produces Undetermined.

A valid non-empty path satisfying preliminary
requirements produces Adaptable.

Invalid paths or unsupported requirements produce
typed errors.

Adaptable does not guarantee successful execution
for every possible input value.

## 12. Conversion Composition

ConvertChain executes an explicitly supplied non-empty
conversion path.

```mermaid
flowchart TD
    Source["Borrowed source"]
    Preflight["Complete path preflight"]
    First["Conversion A to B"]
    Intermediate["Owned intermediate B"]
    Second["Conversion B to C"]
    Final["Owned result C"]
    Failure["Release owned temporaries"]

    Source --> Preflight
    Preflight --> First
    First --> Intermediate
    Intermediate --> Second
    Second --> Final

    Preflight -.-> Failure
    First -.-> Failure
    Second -.-> Failure
```

All steps must pass structural and declarative
preflight before the first conversion executes.

The same requested policy applies independently
to every step.

Value-dependent conditions are evaluated when
their respective source values become available.

The orchestrator owns the current intermediate value
while producing the next owned value.

After a successful replacement, the previous
intermediate object is destroyed.

The orchestration algorithm requires linear time
in path length, excluding provider operation costs.

Auxiliary orchestrator storage remains constant
with respect to path length.

At most two direct conversion result objects coexist
during replacement, excluding the borrowed original
source and additional provider-managed objects.

An empty execution path is rejected.

No implicit clone, identity conversion or automatic
selection is performed.

Repeated operations and paths returning to their
initial association are supported.

The 66-step qualification demonstrates repeated
explicit conversion and progressive destruction.

## 13. Composition Guarantees and Limitations

Every step must independently satisfy its
applicable conversion requirements.

An accepted information loss is not automatically
recovered by subsequent operations.

Stepwise preservation and reversibility declarations
do not by themselves establish a global composed
semantic contract.

The initial implementation does not calculate
a complete aggregate conversion guarantee.

A later step may reject its actual intermediate value
even after successful path preflight.

Such rejection prevents further execution and releases
owned intermediate values.

Previous external provider effects are not implicitly
rolled back.

Automatic graph discovery, ranking, path optimization
and ambiguity resolution remain subsequent requirements.

## 14. Ownership and Lifetime

Conversion definitions borrow their endpoint associations.

The associations must remain alive, stable and not
moved from while referenced.

A conversion path borrows its sequence storage and
selected conversion instances during execution.

All applicable provider functions and RTTI metadata
must remain available throughout their use.

The final semantic result independently borrows
its target association.

Native object ownership does not imply ownership
of every resource referenced by that object.

A converter must ensure that its result owns its
required data or borrows dependencies with sufficient
remaining lifetime.

In particular, a composed conversion result must not
retain a dangling reference to a destroyed intermediate.

Callers and providers must prevent concurrent or
reentrant invalidation of active objects, definitions,
operations and path storage.

Provider code must preserve applicable source lifetime
and assessed conversion conditions.

No automatic deep copy, lifetime graph, borrow tracking,
reference counting or synchronization is introduced.

These requirements remain obligations of compatible
trusted native consumers.

## 15. Errors and Exceptions

| Condition | Outcome |
| --- | --- |
| Invalid identity or descriptor construction | invalid_argument |
| Invalid conversion factory types | invalid_argument |
| Invalid representation comparison input | invalid_argument |
| Empty or incompatible semantic source | invalid_argument |
| Invalid conversion instance | InvalidState |
| Invalid referenced endpoint state during conversion | InvalidState |
| Unsupported preservation or reversibility requirement | operation_not_supported |
| Required validator or assessment unavailable | operation_not_supported |
| Invalid assessment enumerator | invalid_argument |
| Incorrect or empty native conversion output | invalid_argument |
| Disconnected conversion path | invalid_argument |
| Empty chain execution | invalid_argument |
| Provider-declared failure | Applicable provider error |
| Native exception | Propagated exception |

Errors from validators, assessors and converters
are propagated according to the existing native
typed result contracts.

Provider implementations must not return failed
results containing a successful error code.

Ownership cleanup occurs during normal failure
returns and native exception unwinding.

No automatic transaction or rollback guarantee
is introduced.

## 16. Trust and Authority

Native converters, assessors and validators execute
within the applicable trusted native environment.

These operations are not necessarily pure.

They may have observable effects or depend on
external state.

Conversion identity, compatible native types,
declared guarantees and successful validation
do not confer resource authority.

Task 033 introduces no additional authority grant.

Conversion checks alone provide neither isolation nor invocation
authority. See [authority enforcement](authority-enforcement.md)
and [isolation admission](isolation-admission.md) for the applicable
boundaries.

Untrusted callers must not gain access to protected
operations merely through a conversion declaration.

Resource limits, cancellation and execution deadlines
must be established by the applicable execution
and invocation mechanisms.

## 17. Demonstrations

The behavioral tests exercise:

- Exact milliseconds-to-seconds conversion.
- Value-dependent preservation and reversibility.
- Explicit authorization of information loss.
- Mandatory source and target validation.
- Rejection of incorrectly produced native values.
- Composition through non-movable intermediate objects.
- Explicit conversion paths with unavailable requirements.
- Cleanup following provider failures and exceptions.

The independent SDK consumer demonstrates exact
conversion, conditional conversion, explicit loss
acceptance and reversible round-trip composition.

The SDK numeric examples use a restricted application
domain and reject unsafe or unsupported values
before floating-point-to-integer conversion.

These restrictions belong to the example contracts,
not the generic engine conversion mechanisms.

## 18. Observed Object Layouts

All values are measured in bytes.

| Type | MSVC Debug | Other tested ordinary builds | Alignment |
| --- | ---: | ---: | ---: |
| ECompatibility | 4 | 4 | 4 |
| SRepresentationComparison | 16 | 16 | 4 |
| ConversionId | 40 | 32 | 8 |
| SConversionGuarantees | 8 | 8 | 4 |
| ConversionDescriptor | 80 | 72 | 8 |
| NativeConversion | 96 | 88 | 8 |
| SConversionPolicy | 4 | 4 | 1 |
| ConversionPathView | 16 | 16 | 8 |
| SemanticValueView | 24 | 24 | 8 |
| SemanticValue | 24 | 24 | 8 |

NativeConversion adds two function pointers to
its owned conversion descriptor.

ConversionPathView does not own path storage.

Individual semantic information container sizes
remain unchanged.

The measurements exclude separately allocated strings,
owned objects, path storage, allocator metadata
and fragmentation.

Observed layouts are not portable ABI guarantees.

## 19. Performance Qualification

The optional conversion benchmark targets are:

- ue_run_conversion_benchmarks
- ue_run_conversion_allocation_benchmarks

Both executables share the same workload implementation.

Timing and allocation instrumentation are built
into separate executables.

Benchmark operations and measurement loops use
separate translation units.

Interprocedural optimization is disabled.

MSVC uses Release optimization /O2.
GCC and Clang use Release optimization -O3.

The workload uses 256 distinct exact duration values
and corresponding fractional duration values.

Definition construction, association construction
and path storage are outside the measured loops.

The benchmark associations do not provide content
validators.

Timing qualification includes 33 series and 231
measured batches, with seven measured batches
and one warm-up per series.

Light workloads use 1048576 iterations per batch.

Successful ownership-producing workloads use
131072 iterations per batch.

All measured batch checksums match the expected
operation counts.

### Median Timing Results

All values are expressed in nanoseconds per operation.

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Native representation comparison | 25.902 | 9.994 | 12.350 |
| Conversion requirements | 3.197 | 3.645 | 3.856 |
| Direct native exact conversion | 43.901 | 10.779 | 15.021 |
| Dynamic exact conversion | 71.181 | 27.235 | 23.024 |
| Dynamic conditional conversion | 83.857 | 29.874 | 29.297 |
| Conditional conversion rejection | 19.741 | 15.127 | 12.450 |
| Declared loss rejection | 14.979 | 11.322 | 11.378 |
| Two-step path assessment | 15.738 | 8.858 | 11.284 |
| Manual two-step conversion sequence | 124.699 | 37.795 | 68.178 |
| Composed two-step conversion chain | 149.596 | 57.656 | 84.342 |
| Conversion chain preflight rejection | 28.647 | 14.119 | 17.796 |

The direct native reference produces an owned Value
using the same exact conversion callback as the
dynamic exact conversion.

The manual sequence executes the same two dynamic
conversions as the composed conversion chain.

All successful workloads check their produced native
content and applicable semantic association.

### Observed Differences Between Medians

| Comparison | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Dynamic exact minus direct native | 27.280 | 16.456 | 8.003 |
| Conditional minus dynamic exact | 12.676 | 2.639 | 6.273 |
| Composed chain minus manual sequence | 24.897 | 19.861 | 16.164 |

These differences estimate the additional cost
observed for the measured execution paths.

They do not isolate individual instructions
or establish portable execution latency.

Compiler optimizations, runtime libraries, allocator
behavior, scheduling and environmental variation
affect the results.

## 20. Allocation Qualification

All three toolchains pass the positive instrumentation
control.

The allocation qualification includes 33 measured
series and 33000 measured iterations.

Results are identical across the three toolchains.

| Operation | Allocations | Requested bytes | Deallocations |
| --- | ---: | ---: | ---: |
| Native representation comparison | 0 | 0 | 0 |
| Conversion requirements | 0 | 0 | 0 |
| Direct native exact conversion | 1 | 4 | 1 |
| Dynamic exact conversion | 1 | 4 | 1 |
| Dynamic conditional conversion | 1 | 4 | 1 |
| Conditional conversion rejection | 0 | 0 | 0 |
| Declared loss rejection | 0 | 0 | 0 |
| Two-step path assessment | 0 | 0 | 0 |
| Manual two-step conversion sequence | 2 | 8 | 2 |
| Composed two-step conversion chain | 2 | 8 | 2 |
| Conversion chain preflight rejection | 0 | 0 | 0 |

All table values are expressed per measured operation.

The measured native objects each contain one int
and occupy four bytes.

Across all measured allocation series, the instrumentation
records 21000 allocations, 84000 requested bytes
and 21000 deallocations, excluding positive controls.

No additional ordinary C++ allocation is observed
for the dynamic conversion paths relative to their
applicable native reference.

No additional ordinary C++ allocation is observed
for the composed chain relative to the manual sequence.

The instrumentation does not comprehensively measure
aligned allocations, allocator metadata, fragmentation,
runtime-internal allocation mechanisms or other threads.

The results do not establish allocation freedom
for arbitrary provider operations.

## 21. Optimization Policy

The measured workloads do not justify introducing
mandatory path caching, custom allocation infrastructure,
identity interning or additional inline object storage.

The initial implementation preserves the independent
native path and explicit ownership contracts.

Further optimization requires representative evidence
and must preserve all applicable guarantees.

## 22. Behavioral Qualification

Task 033 introduces five additional CTest suites
and extends the existing identity suite.

| Suite | Added behavioral scenario groups |
| --- | ---: |
| Conversion identity | 6 |
| Compatibility | 9 |
| Conversion descriptor | 8 |
| Native conversion | 10 |
| Conversion policy | 8 |
| Conversion chain | 12 |
| Total | 53 |

Additional compile-time assertions verify applicable
type and construction constraints.

Incremental qualification and contract audit produce
306 successful ordinary CTest executions.

The additional contract audit qualifies:

- A chain of 66 explicit conversions.
- Creation and destruction of 65 tracked intermediate objects.
- A peak of two simultaneously live tracked intermediates.
- Rejection of unavailable mandatory validation in a later step.
- Cleanup after target validation failure or exception.
- Cleanup after an assessment exception.

The long-chain test leaves no tracked intermediate
object alive after execution.

The independent SDK consumer exercises the public
conversion interfaces in all six ordinary development
configurations.

## 23. Instrumented Diagnostics

Eleven information foundation test suites are executed
under dedicated sanitizer configurations per toolchain.

| Environment | Diagnostics | Tests | Duration |
| --- | --- | ---: | ---: |
| MSVC | ASan | 11/11 | 1.01 s |
| GCC | ASan, UBSan, LSan | 11/11 | 0.16 s |
| Clang | ASan, UBSan, LSan | 11/11 | 0.14 s |
| Total | | 33/33 | 1.31 s |

All three filtered test inventories match their
expected eleven entries.

No sanitizer diagnostic is reported.

The independently installed SDK consumer is not
included in these instrumented configurations.

Successful diagnostics do not establish universal
memory safety, thread safety or lifetime correctness.

### Integrated Qualification

The integrated qualification validates twelve ordinary build
configurations on Windows and Linux.

Eight configurations provide executable test inventories.

| Configuration | Tests | Duration |
| --- | ---: | ---: |
| MSVC Debug | 34/34 | 8.78 s |
| MSVC Release | 34/34 | 8.31 s |
| GCC Debug | 36/36 | 3.72 s |
| GCC Release | 36/36 | 3.83 s |
| Clang Debug | 36/36 | 4.24 s |
| Clang Release | 36/36 | 3.83 s |
| MSVC without application | 18/18 | 6.39 s |
| GCC without application | 18/18 | 3.23 s |
| Total | 248/248 | 42.33 s |

The remaining four configurations successfully build
without registering tests.

The integrated qualification includes eight independent
installed SDK consumer executions.

All nine optional benchmark executable targets build
or remain up to date under each of the three toolchains.

The resulting benchmark build matrix contains
27 successful target qualifications.

Task 033 therefore records:

- 306 incremental ordinary CTest executions.
- 248 integrated ordinary CTest executions.
- 554 successful ordinary CTest executions in total.
- 33 successful instrumented CTest executions.
- 231 measured timing batches.
- 33 measured allocation series.

These execution counts include repeated tests across
configurations and qualification stages.

### Distribution Qualification

Five packaging configurations produce eleven
development distribution archives.

| Profile | Installed files |
| --- | ---: |
| Runtime | 5 |
| SDK | 27 |
| Complete | 50 |

The Runtime profile inventory remains unchanged
relative to Task 032.

The SDK includes five additional public headers.

The Complete profile additionally includes the
conversion and compatibility documentation.

The initial integrated qualification observes the
following compressed archive sizes in bytes:

| Toolchain | Runtime | SDK | Complete |
| --- | ---: | ---: | ---: |
| MSVC | 32689 | 97270 | 269473 |
| GCC | 22642 | 27033 | 164165 |
| Clang | 21080 | 25757 | 162024 |

The library-only configurations produce additional
SDK archives of 97282 bytes with MSVC and
27003 bytes with GCC.

All eleven archives pass the packaging qualification.

The packaging process reports:

- Eleven generated SHA-256 checksums.
- Twenty-four successful standalone scenarios.
- Eight successful independent archive SDK consumers.
- Eight successful SDK version validations.
- Six verified binary transfers.

Archive sizes describe the initial local qualification
snapshot before final documentation completion.

They do not establish deterministic archive sizes
or reproducible binary output across environments.

The development archives measured here carried version 0.1.0.
These observations concern that snapshot. See the [roadmap](roadmap.md)
for current release status.

### Documentation Qualification

The Round 30 decision inventory contains all
ten expected technical decisions.

The project documentation contains 75 Mermaid
diagram blocks, including five introduced by Task 033.

Diagram inventory verification does not establish
successful graphical rendering.

Source formatting and Git whitespace validation
complete successfully.

## 24. Technical Decisions

| ID | Decision |
| --- | --- |
| CC-30-01 | Preserve distinct dimensions of compatibility. |
| CC-30-02 | Distinguish compatible, adaptable, incompatible and undetermined states. |
| CC-30-03 | Preserve an open and extensible conversion model. |
| CC-30-04 | Define independent conversion identities, versions and explicit endpoints. |
| CC-30-05 | Distinguish preservation, information loss and reversibility guarantees. |
| CC-30-06 | Apply restrictive default conversion policies and preserve mandatory requirements. |
| CC-30-07 | Separate structural, source, conditional and target validation. |
| CC-30-08 | Establish explicit ownership and lifetime contracts for conversion. |
| CC-30-09 | Support explicit composition without assuming transitive compatibility. |
| CC-30-10 | Preserve applicable authority, effect and extensibility requirements. |

Task 033 establishes the initial native implementation
of these decisions.

Task 033 leaves generalized compatibility relations, contextual
requirements, automatic conversion path selection, external conversion
mechanisms and untrusted execution outside its scope. Automatic
[contribution resolution](resolution-binding.md) selects among
contributions and does not search for a chain of conversions.

## 25. Qualification Traceability

Task 033 provides additional evidence for:

- Q-02: Dynamic representations and custom types.
- Q-03: Conversion and compatibility.
- Q-04: Ownership, borrowing and lifetime.
- Q-09: Initial static native extensibility.
- Q-18: Initial explicit conditional composition.
- Q-26: External native SDK integration.
- Q-30: Performance and resource efficiency.

Complete qualification remains subject to each
applicable architectural requirement.

Initial conversion composition does not establish
general capability composition or recursive extension.

## 26. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Dynamic Information and Representation](dynamic-information.md)
- [Semantic Types and Representation Extension](representation-extension.md)
- [Native Foundation Qualification](native-foundation-qualification.md)
- [SDK Integration](sdk-integration.md)
- [Dynamic Contracts](dynamic-contracts.md)
