# Semantic Types and Representation Extension

## 1. Purpose

Task 032 establishes the initial semantic information
and native representation extension mechanisms.

The implementation separates semantic identity,
representation identity and native type identity.

Consumers can introduce custom semantic types,
representations and validation operations without
modifying engine production code.

Native information remains independently usable.

## 2. Public Interface

| Header | Responsibility |
| --- | --- |
| ue/information/Identity.hpp | Strongly typed canonical identities |
| ue/information/Descriptor.hpp | Versioned semantic and representation descriptors |
| ue/information/NativeRepresentation.hpp | Explicit native associations and optional validation |
| ue/information/SemanticValue.hpp | Borrowed and owned semantic information |

These interfaces extend the native dynamic information
mechanisms introduced by Task 031.

No mandatory registry, global engine instance or
additional third-party dependency is introduced.

### Installed identity and descriptor declarations

Include `ue/information/Identity.hpp`. The nine public aliases are
SemanticTypeId, RepresentationId, ConversionId, ContractId,
ContractPropertyId, ContributionId, ExtensionId, ContributionKindId
and ExtensionPointId. Each is a distinct typed value implementing the
same canonical grammar. The underlying detail template and tags are not
independent public extension points.

| Identity operation | Contract shared by all nine aliases |
| --- | --- |
| Default construction | noexcept empty identity. |
| Copy construction/assignment | Owns independent text according to std::string semantics; may allocate. |
| Move construction/assignment | noexcept; source cleared after transfer, self move-assignment preserved. |
| Parse | Static TResult of the corresponding alias from string_view; validates canonical grammar and owns copied text. Invalid text is invalid_argument; allocation may throw. |
| HasValue | noexcept bool, non-empty owned text. |
| Text | noexcept string_view on const lvalues; const rvalue overload deleted. |
| Equality and ordering | Exact same-type textual comparison, defaulted noexcept strong ordering and equality. |

Borrowed text does not extend the identity's lifetime. Do not retain it
across a mutation or destruction which can invalidate the storage.
An empty identity is not a valid canonical ID.

Include `ue/information/Descriptor.hpp` for SemanticTypeDescriptor and
RepresentationDescriptor. Both are copy constructible, move constructible
noexcept, not default constructible or assignable.

| Descriptor operation | Parameters and result |
| --- | --- |
| SemanticTypeDescriptor::Create | SemanticTypeId by value and SVersion; TResult<SemanticTypeDescriptor>, invalid_argument for absent ID. |
| SemanticTypeDescriptor::HasValue | noexcept bool, ID present. |
| SemanticTypeDescriptor::Id | noexcept const SemanticTypeId& on const lvalues; rvalue overload deleted. |
| SemanticTypeDescriptor::Version | noexcept SVersion by value. |
| RepresentationDescriptor::Create | RepresentationId by value, SVersion and const SemanticTypeDescriptor&; TResult<RepresentationDescriptor>. Copies semantic identity and version into owned metadata; invalid_argument for absent required identity. |
| RepresentationDescriptor::HasValue | noexcept bool, both identities present. |
| RepresentationDescriptor::Id, SemanticId | noexcept borrowed const typed identity references on const lvalues; const rvalue overloads deleted. |
| RepresentationDescriptor::Version, SemanticVersion | noexcept SVersion values; independent representation and semantic versions. |

Creation and copying are not blanket no-throw operations. The
representation descriptor does not borrow the source semantic descriptor.
Metadata presence does not establish semantic compatibility or native
association.

### Installed native association and semantic value declarations

Include `ue/information/NativeRepresentation.hpp`. NativeRepresentation
owns a RepresentationDescriptor and associates it explicitly with an
RTTI type and optional trusted validation function. Copy construction
is available; move construction is noexcept; assignment and default
construction are unavailable.

| Public operation | Contract |
| --- | --- |
| Create<T> | Static TResult<NativeRepresentation> from descriptor by value and compatible native type. No validator. |
| CreateValidated<T, Validator> | Same result, with fixed function reference TResult<void>(const T&) as validator. |
| HasValue | noexcept bool, descriptor presence. |
| Descriptor | noexcept const descriptor reference on const lvalues; rvalue overload deleted. |
| NativeType | noexcept pointer to const type_info, null when absent. |
| Matches | noexcept bool, exact RTTI equality with a live ValueView. |
| CanValidate | noexcept bool, descriptor and validation callback present. |
| Validate | TResult<void>; invokes the enabled validator after native type matching. Invalid type or absence is invalid_argument; matching value without validator is operation_not_supported. |

Creation rejects absent descriptors as invalid_argument. Native type
matching is not content validation. The validation function can throw;
its result is not proof of trust, authority or future validity of mutable
content. Keep the corresponding implementation code alive.

Include `ue/information/SemanticValue.hpp`. SemanticValueView borrows
both a stable NativeRepresentation and the underlying native object.
SemanticValue owns a Value but borrows the same stable association.
Neither owner nor view grants semantic conversion or authority.

| Operation | SemanticValueView | SemanticValue |
| --- | --- | --- |
| Default construction | noexcept absent view | noexcept absent owner |
| Copy | Copies borrowed view | Deleted |
| Move | Ordinary borrowed-value transfer | noexcept ownership transfer; source becomes absent |
| Bind | Static noexcept TResult<SemanticValueView> from const association reference and ValueView | Static noexcept TResult<SemanticValue> from const association reference and Value&& |
| HasValue | noexcept association presence | noexcept association presence |
| Association | noexcept const NativeRepresentation pointer | Same |
| NativeView | noexcept borrowed ValueView | Use AsReadOnly followed by NativeView |
| AsReadOnly | Already a read-only semantic view | noexcept const-lvalue-qualified SemanticValueView; const rvalue overload deleted |
| AsNativeMutable | Not exposed | noexcept lvalue-qualified MutableValueView |
| CanClone | Not exposed | noexcept underlying Value clone availability |
| Clone | Not exposed | TResult<SemanticValue>, independent underlying clone and same borrowed association |
| Validate | TResult<void>, explicit content check | TResult<void>, delegates to read-only view |
| Reset | Not exposed | noexcept clears association and releases owned value |

Both Bind overloads reject native type mismatch as invalid_argument;
the const-rvalue association overloads are deleted. Owned binding
checks before moving the source Value, so a failed match does not
consume it. Bind is not content validation. Validate on an absent
semantic value returns InvalidState; otherwise validator semantics
apply. Clone propagates underlying Value errors and may throw.
Keep the association, its descriptor and implementation alive and
stable. Mutating a native view does not automatically revalidate
semantic content. No automatic synchronization or persistent
serialization follows from these native declarations.

## 3. Identity Architecture

```mermaid
flowchart TD
    Semantic["Semantic identity"]
    Representation["Representation identity"]
    Native["Native type identity"]

    Semantic -->|"Meaning"| Representation
    Representation -->|"Explicit association"| Native
```

Semantic identity identifies the meaning of information.

Representation identity identifies the conventions
used to represent that information.

Native type identity identifies a concrete native
object type in a compatible C++ environment.

Native type equality does not imply semantic equality.

No automatic semantic identity is derived from C++ RTTI.

## 4. Canonical Identifiers

SemanticTypeId and RepresentationId are distinct
strongly typed identities.

Both use the same initial canonical grammar:

```text
identifier = segment ("." segment)+
segment    = [a-z][a-z0-9_]*
```

Examples:

- example.duration
- example.milliseconds
- org.example.geometry.point_3d

Identifiers contain at least two non-empty segments.

Validation is case-sensitive and does not normalize input.

Whitespace, empty segments, embedded null characters
and non-canonical characters are rejected.

The initial grammar is ASCII-based.

External identity systems may be associated explicitly
with canonical engine identities.

The primitive does not impose an arbitrary maximum
identifier length or segment count.

Untrusted input boundaries must establish appropriate
resource limits before processing external identifiers.

### Identity Operations

| Operation | Contract |
| --- | --- |
| Default construction | Empty identity |
| Parse | Validate and own canonical text |
| HasValue | Non-empty canonical identity |
| Text | Borrowed read-only text |
| Equality | Exact textual equality |
| Ordering | Strong lexical ordering |
| Copy | Preserve identity |
| Move between distinct identities | Transfer identity and empty source |

Invalid input produces invalid_argument.

Native allocation exceptions propagate.

Text views must not outlive their underlying storage.

The identities do not establish global uniqueness,
namespace ownership or authority.

## 5. Versioned Descriptors

SemanticTypeDescriptor owns a semantic identity and
its version.

RepresentationDescriptor owns a representation identity,
its version and the associated semantic identity and
semantic version.

```mermaid
flowchart TD
    Semantic["SemanticTypeDescriptor"]
    SemanticId["SemanticTypeId"]
    SemanticVersion["Semantic version"]
    Representation["RepresentationDescriptor"]
    RepresentationId["RepresentationId"]
    RepresentationVersion["Representation version"]

    Semantic --> SemanticId
    Semantic --> SemanticVersion

    Representation --> RepresentationId
    Representation --> RepresentationVersion

    Representation -->|"Owned identity"| SemanticId
    Representation -->|"Owned version"| SemanticVersion
```

The association does not borrow the original semantic
descriptor.

The descriptors own their respective identities.

Semantic and representation versions evolve independently.

SVersion is reused as a version number structure,
without coupling descriptor versions to the engine version.

Version 0.0.0 is a valid explicit version.

Version equality alone does not establish contract
equivalence or compatibility.

### Construction and Lifetime

Descriptors are created through validating factories.

Empty identities and invalid semantic associations
are rejected with invalid_argument.

Descriptors are copy constructible and move constructible.

Default construction and assignment are not provided.

Moving a valid descriptor empties its source identities.

A published descriptor must remain stable while borrowed.

The initial interfaces provide identity and version
metadata, not a complete semantic schema language.

## 6. Explicit Native Associations

NativeRepresentation owns a RepresentationDescriptor
and associates it with native RTTI.

The Create factory declares the expected native type
through an explicit template argument.

Complete compatible custom object types are supported.

Native arrays can participate in borrowed representations
without losing their type or extent.

Native RTTI is not a portable external identifier.

Matches compares exact native type information.

No implicit numeric, inheritance, pointer or array
conversion is performed.

An empty association or native view does not match.

Multiple native associations may coexist without
a mandatory global registry.

```mermaid
flowchart LR
    Integer["Native int"]
    Floating["Native double"]
    Duration["Duration representation"]
    Temperature["Temperature representation"]

    Integer --> Duration
    Integer --> Temperature
    Floating --> Duration
```

An association is an explicit declaration made by
its provider.

The engine does not infer that independently declared
associations are semantically compatible.

Selection and ambiguity resolution require additional
contribution and resolution mechanisms.

## 7. Semantic Information

SemanticValueView combines a native ValueView with
a borrowed NativeRepresentation.

SemanticValue combines an exclusively owned Value
with a borrowed NativeRepresentation.

```mermaid
flowchart TD
    Association["NativeRepresentation"]
    Borrowed["SemanticValueView"]
    Owned["SemanticValue"]
    View["ValueView"]
    Value["Value"]
    Object["Native object"]

    Borrowed -->|"Borrow"| Association
    Owned -->|"Borrow"| Association

    Borrowed --> View
    Owned --> Value

    View -->|"Borrow"| Object
    Value -->|"Own"| Object

    Owned -->|"Read-only projection"| Borrowed
```

Association metadata is not copied into every value.

The initial implementation adds one association
pointer to each semantic container.

### Binding

Binding checks native type compatibility.

Incompatible or empty native inputs are rejected.

Owned binding validates the association before
transferring native ownership.

Rejected owned binding preserves the supplied Value
and its owned object.

Successful owned binding transfers exclusive ownership.

Binding does not invoke content validation.

### Ownership and Projection

SemanticValueView is trivially copyable and non-owning.

SemanticValue is movable and non-copyable.

Read-only projection preserves the associated definition
and the native object address.

AsNativeMutable exposes native mutable access.

Native mutation does not change the declared semantic
identity, but may invalidate content constraints.

Clone preserves the native cloning policy and reuses
the same borrowed association.

Cloning does not implicitly validate content.

## 8. Lifetime Contracts

Both semantic containers borrow their association.

The association must remain alive, stable and not
moved from while semantic containers use it.

Borrowed native objects must independently remain alive.

An owned semantic object remains at a stable native
address during ownership transfer.

Replacing an occupied owner destroys its previous
native object and transfers the incoming association,
ownership and operation policy.

Reset and destruction invalidate views of the
destroyed native object.

Moving an association does not update existing
references to that association.

HasValue reports the container state, not the
continued lifetime of every referenced object.

The initial implementation provides no automatic
borrow tracking, reference counting or synchronization.

Direct temporary association binding is rejected
by deleted overloads.

These overloads do not prevent every possible
dangling-reference construction in C++.

Callers must prevent incompatible concurrent access,
reentrant owner invalidation and premature destruction.

## 9. Extensible Content Validation

NativeRepresentation may expose a validation operation.

CreateValidated associates a typed native function
with the selected native representation.

The validator receives a const reference to the
concrete native object and returns TResult<void>.

A generated adapter performs checked native access
before invoking the typed function.

```mermaid
flowchart TD
    Request["Explicit Validate"]
    State{"Valid association and native type?"}
    Available{"Validator available?"}
    Invalid["invalid_argument"]
    Unsupported["operation_not_supported"]
    Adapter["Checked native access"]
    Validator["Provider-defined validator"]
    Result["Typed outcome or native exception"]

    Request --> State
    State -->|"No"| Invalid
    State -->|"Yes"| Available
    Available -->|"No"| Unsupported
    Available -->|"Yes"| Adapter
    Adapter --> Validator
    Validator --> Result
```

The initial validator mechanism uses a function
reference template parameter and an erased function
pointer.

It does not require std::function or dynamically
allocated callback storage.

Stateful and contextual validation mechanisms
remain subject to subsequent extension requirements.

### Explicit Execution

Matching and binding do not invoke validators.

Cloning does not invoke validators.

Each explicit Validate call performs its applicable
validation operation.

Validation results are not cached.

A missing validation operation is not successful
validation.

A successful validation describes the evaluated
content under the applicable validation conditions.

It does not guarantee permanent validity after mutation.

### Custom Representation Demonstration

The test consumer defines two native representations
of a custom bounded ratio:

| Representation | Native type | Valid range |
| --- | --- | --- |
| Percentage | SPercentage | 0 to 100 |
| Per mille | SPerMille | 0 to 1000 |

The percentage validator also rejects non-finite values.

Both representations reference the same semantic identity.

Their respective validators are defined by the consumer,
not by the engine.

The independent SDK example additionally defines
and validates a custom nonnegative duration representation.

## 10. Errors and Outcomes

| Operation or condition | Outcome |
| --- | --- |
| Invalid canonical identity | invalid_argument |
| Empty descriptor identity | invalid_argument |
| Invalid native association | invalid_argument |
| Incompatible semantic binding | invalid_argument |
| Invalid native validation input | invalid_argument |
| Empty semantic container validation | InvalidState |
| Validation operation unavailable | operation_not_supported |
| Successful content validation | Successful TResult<void> |
| Invalid content | Provider-defined error |
| Native validator exception | Propagated exception |
| Empty or unsupported clone | Existing Value error semantics |

Providers must preserve the engine's applicable
typed result and error contracts.

Native exceptions are not silently converted into
successful outcomes.

No transactional rollback of arbitrary provider
effects is implied.

## 11. Trust and Authority

Native associations and validators operate within
a compatible native trust environment.

A validator is not necessarily pure or free of
observable effects.

A const reference does not establish deep immutability,
effect freedom or authority restrictions.

The explicit dispatch test demonstrates this
distinction through a mutable diagnostic counter.

Semantic identity does not confer authority.

Native type checking is not hostile-code isolation.

Validators and RTTI metadata must remain available
throughout their applicable use.

Cross-module unloading, external ABI integration
and execution of untrusted validators require
additional mechanisms and qualification.

## 12. Observed Object Layouts

All values are measured in bytes.

| Type | MSVC Debug | Other tested ordinary builds | Alignment |
| --- | ---: | ---: | ---: |
| SemanticTypeId | 40 | 32 | 8 |
| RepresentationId | 40 | 32 | 8 |
| SemanticTypeDescriptor | 56 | 48 | 8 |
| RepresentationDescriptor | 112 | 96 | 8 |
| NativeRepresentation | 128 | 112 | 8 |
| SemanticValueView | 24 | 24 | 8 |
| SemanticValue | 24 | 24 | 8 |

The three Release benchmark environments report
32 bytes for both std::string and SemanticTypeId.

The existing ValueView, MutableValueView and Value
containers remain 16 bytes in the tested environments.

The optional validation operation adds eight bytes
to the native representation definition.

It does not increase individual semantic container sizes.

These observations exclude dynamically allocated
string storage, owned objects, allocator metadata
and fragmentation.

They are not portable ABI guarantees.

## 13. Performance Qualification

The optional representation benchmarks are available
through the following CMake targets:

- ue_run_representation_benchmarks
- ue_run_representation_allocation_benchmarks

Both executables share the same workload implementation.

Timing and allocation instrumentation are built
into separate executables.

The benchmark operations and measurement loops
use separate translation units.

Interprocedural optimization is disabled.

MSVC uses Release optimization /O2.
GCC and Clang use Release optimization -O3.

The timing qualification includes 39 series,
each containing one warm-up and seven measured batches.

All 273 measured batch checksums matched expectations.

### Median Timing Results

All values are expressed in nanoseconds per
measured operation.

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Short identity parsing | 20.238 | 9.189 | 13.152 |
| Long identity parsing | 169.065 | 121.722 | 176.831 |
| Invalid identity rejection | 16.074 | 10.016 | 11.343 |
| Long identity equality | 9.262 | 4.618 | 4.430 |
| Association construction and destruction | 94.958 | 28.400 | 27.772 |
| Native representation matching | 2.749 | 1.253 | 1.237 |
| Native representation rejection | 3.107 | 3.378 | 3.008 |
| Borrowed semantic binding | 8.638 | 2.350 | 3.137 |
| Direct native validation | 1.703 | 3.099 | 3.247 |
| Erased native validation | 6.433 | 4.863 | 4.215 |
| Semantic validation | 10.152 | 5.032 | 4.837 |
| Native ownership construction and destruction | 37.230 | 9.567 | 9.094 |
| Semantic ownership construction and destruction | 40.181 | 11.868 | 10.360 |

The short identifier contains three characters.

The long identifier contains 136 characters.

The validation workloads alternate valid and
invalid integer percentage objects.

Metadata is constructed outside measured hot paths.

The measured ownership reference is Value, not
a raw native object or std::unique_ptr.

The ownership measurements include native access,
result verification and destruction.

Measurements include external function calls,
loop execution and checksum computation.

These are batch-average timings, not isolated
operation latency measurements.

Fixed workloads, cache effects, compiler optimization,
runtime implementation and environmental variation
limit the interpretation of measured differences.

## 14. Allocation Qualification

All three toolchains passed the instrumentation
positive control.

The allocation qualification includes 39 series
and 39000 measured iterations.

The following values are expressed per operation.

| Operation | Allocations | MSVC requested bytes | GCC and Clang requested bytes |
| --- | ---: | ---: | ---: |
| Short identity parsing | 0 | 0 | 0 |
| Long identity parsing | 1 | 144 | 137 |
| Invalid identity rejection | 0 | 0 | 0 |
| Long identity equality | 0 | 0 | 0 |
| Association construction and destruction | 2 | 80 | 67 |
| Native matching | 0 | 0 | 0 |
| Native rejection | 0 | 0 | 0 |
| Borrowed semantic binding | 0 | 0 | 0 |
| Direct native validation | 0 | 0 | 0 |
| Erased native validation | 0 | 0 | 0 |
| Semantic validation | 0 | 0 | 0 |
| Native ownership construction and destruction | 1 | 4 | 4 |
| Semantic ownership construction and destruction | 1 | 4 | 4 |

Observed allocation and deallocation counts match
in every measured series.

The measured semantic ownership path introduces
no additional ordinary C++ allocation relative
to the native Value reference.

Short string storage avoids dynamic allocation
in the tested Release environments.

The instrumentation does not comprehensively measure
aligned allocations, allocator metadata, fragmentation,
runtime-internal allocation mechanisms or other threads.

The measurements do not establish allocation freedom
for arbitrary provider-defined validators.

## 15. Optimization Policy

The measured workloads do not justify introducing
mandatory identity interning, caching, shared ownership
or custom allocation infrastructure.

Definition construction and value manipulation remain
separate responsibilities.

Metadata ownership is explicit, and repeated value
manipulation borrows stable definitions.

Native-only consumers retain their independent
representation path.

Future optimizations require evidence and must
preserve applicable contracts.

## 16. Behavioral Qualification

Task 032 adds five test executables.

| Suite | Behavioral scenario groups |
| --- | ---: |
| Identity | 12 |
| Descriptor | 6 |
| Native representation | 7 |
| Semantic value | 11 |
| Representation extension | 8 |
| Total | 44 |

The identity test groups are instantiated separately
for both identity categories.

Individual valid and invalid inputs within groups
are not counted as separate CTest entries.

Additional compile-time assertions verify applicable
type, construction and lifetime constraints.

The Task 031 information suite retains its
22 behavioral scenarios.

Incremental qualification and contract audit produced
162 successful ordinary CTest executions.

The additional audit verifies occupied-owner replacement
and exclusively explicit validation dispatch.

### Integrated Local Qualification

The complete local qualification succeeded across twelve
build configurations.

| Environment | CTest | Duration |
| --- | ---: | ---: |
| MSVC Debug | 29/29 | 7.70 s |
| MSVC Release | 29/29 | 6.55 s |
| GCC Debug | 31/31 | 3.35 s |
| GCC Release | 31/31 | 2.86 s |
| Clang Debug | 31/31 | 3.62 s |
| Clang Release | 31/31 | 3.14 s |
| MSVC without application | 13/13 | 5.13 s |
| GCC without application | 13/13 | 3.30 s |
| Total | 208/208 | 35.65 s |

All twelve test inventories matched their expected counts.

The four configurations without tests registered no tests.

All seven benchmark executables were successfully built
or confirmed up to date across the three toolchains.

### Distribution Qualification

| Toolchain | Runtime bytes | SDK bytes | Complete bytes |
| --- | ---: | ---: | ---: |
| MSVC | 32689 | 90111 | 251707 |
| GCC | 22639 | 22634 | 150766 |
| Clang | 21076 | 21376 | 148653 |

The Runtime, SDK and Complete profiles contain
5, 22 and 44 installed files respectively.

Eleven development archives were qualified, including
two SDK archives generated from library-only builds.

The library-only SDK archives occupied 90123 bytes
for MSVC and 22632 bytes for GCC.

All 24 standalone archive scenarios and eight
independent SDK archive consumers succeeded.

The package verification process calculated SHA-256
checksums for all eleven archives.

These observations describe the local development
qualification and not the original published
version 0.1.0 artifacts.

Subsequent documentation changes may affect archive sizes.

## 17. Instrumented Diagnostics

The complete information foundation was qualified
using six test executables per toolchain.

| Environment | Diagnostics | Tests | Duration |
| --- | --- | ---: | ---: |
| MSVC | ASan | 6/6 | 0.61 s |
| GCC | ASan, UBSan, LSan | 6/6 | 0.07 s |
| Clang | ASan, UBSan, LSan | 6/6 | 0.07 s |
| Total | | 18/18 | 0.75 s |

No sanitizer diagnostic was reported in these executions.

The independent installed SDK consumer was not
included in these instrumented configurations.

Successful diagnostics do not establish complete
memory safety, thread safety or lifetime correctness
for arbitrary consumers.

## 18. Technical Decisions

| ID | Decision |
| --- | --- |
| RE-29-01 | Distinguish native, semantic and representation identities. |
| RE-29-02 | Use canonical qualified textual public identities. |
| RE-29-03 | Preserve an open and user-extensible type model. |
| RE-29-04 | Separate semantic and representation descriptors. |
| RE-29-05 | Version semantic types and representations independently. |
| RE-29-06 | Support multiple explicit contextual native associations. |
| RE-29-07 | Use explicitly owned catalogs without a mandatory global registry. |
| RE-29-08 | Distinguish structural, native, semantic and contextual validation. |
| RE-29-09 | Preserve published descriptor immutability and explicit lifetime contracts. |
| RE-29-10 | Support extension of representation families and their applicable operations. |

Task 032 establishes the initial native implementation
of these decisions.

For a catalog of contributions, follow [registration and discovery](contribution-discovery.md)
and [resolution and binding](resolution-binding.md). Task 032 alone
does not provide contextual validation or generalized non-native
representation mechanisms.

Approval of an extension requirement does not imply
its complete operational implementation.

## 19. Qualification Traceability

Task 032 provides additional evidence for:

- Q-02: Dynamic representations and custom types.
- Q-04: Ownership, borrowing and lifetime.
- Q-09: Initial static native extensibility.
- Q-26: External native SDK integration.
- Q-30: Performance and resource efficiency.

Complete qualification remains subject to each
applicable architectural requirement.

Task 033 subsequently introduces initial compatibility
assessment, explicit native conversion, conditional
guarantees and conversion composition.

See [Conversion and Compatibility](conversion-compatibility.md).

## 20. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Dynamic Information and Representation](dynamic-information.md)
- [Native Foundation Qualification](native-foundation-qualification.md)
- [SDK Integration](sdk-integration.md)
