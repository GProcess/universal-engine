# Dynamic Information and Representation

## 1. Purpose

Task 031 establishes the initial native dynamic information
representation mechanisms of Universal Engine.

Native and dynamic representations coexist.

Native consumers are not required to erase their types,
allocate dynamic storage or register semantic descriptors
when direct native interaction is sufficient.

The initial mechanisms operate within compatible native
C++ environments.

## 2. Public Interface

| Header | Responsibility |
| --- | --- |
| ue/information/ValueView.hpp | Read-only borrowed representation |
| ue/information/MutableValueView.hpp | Mutable borrowed representation |
| ue/information/Value.hpp | Exclusively owned representation |

These mechanisms accept an open set of compatible native
object types.

They do not require inheritance from an engine-defined
base class.

### Installed public declarations

All declarations below are in ue::information. Include the indicated
installed header rather than relying on transitive includes.

The concept CNativeObject in `ue/information/ValueView.hpp` requires
an object type identical to its cv-unqualified type and for which sizeof
is valid. It does not impose a semantic identity, trivial copyability,
or copy construction.

| Public operation | ValueView and MutableValueView |
| --- | --- |
| Default construction | noexcept; absent object and native type. |
| Borrow | Static noexcept typed borrowing of a live lvalue. ValueView accepts const or mutable compatible objects; MutableValueView accepts mutable compatible objects only. ValueView's const rvalue overload is deleted. |
| HasValue | noexcept bool observing whether the object pointer is present. |
| NativeType | noexcept pointer to const std::type_info; null for an absent view. |
| TryGet | noexcept typed pointer, const for ValueView and mutable for MutableValueView; null on absent or different native type. No conversion. |
| MutableValueView::AsReadOnly | noexcept ValueView borrowing the same object and type, or an absent view. |

The views are copyable and assignable without copying the object. The
caller owns the object and preserves its lifetime and applicable access
rules. RTTI and the typed pointer are native implementation information,
not portable identities or independently verified provenance.

Include `ue/information/Value.hpp` for exclusive ownership. Value is
default constructible (absent), move constructible and move assignable,
all noexcept; copying is deleted. Destruction releases owned storage.

| Public operation | Contract |
| --- | --- |
| Make<T> | Static Value; forwards construction arguments to a newly owned compatible non-array object. No clone operation is enabled. |
| MakeCopyable<T> | Static Value; additionally requires construction from const T& and enables explicit cloning. |
| HasValue, NativeType | noexcept presence and native RTTI pointer observations. |
| CanClone | noexcept bool; true only when an object and its explicit copy operation exist. |
| Clone | TResult<Value>; independent owned copy through the enabled copy operation. Absent is InvalidState; no copy operation is operation_not_supported. |
| AsReadOnly | noexcept const-lvalue-qualified ValueView; const rvalue overload deleted. |
| AsMutable | noexcept lvalue-qualified MutableValueView. |
| Reset | noexcept void, destroys held storage. |

Make, MakeCopyable and Clone are not noexcept; allocation and applicable
object construction/copy exceptions can propagate. Explicit cloning follows
the stored type's copy semantics, not an engine-defined deep-copy rule.
An absent owner produces absent views. Preserve the actual object's
lifetime and native operation code across every borrowed use; reset,
replacement and destruction can invalidate views. The owner and views
supply no automatic concurrency control.

## 3. Representation Architecture

```mermaid
flowchart TD
    Native["Native C++ object"]
    ReadOnly["ValueView"]
    Mutable["MutableValueView"]
    Owned["Value"]
    Identity["Native type identity"]
    Consumer["Generic consumer"]

    Native --> ReadOnly
    Native --> Mutable
    Native --> Owned

    Owned --> ReadOnly
    Owned --> Mutable
    Mutable --> ReadOnly

    ReadOnly --> Identity
    Mutable --> Identity
    Owned --> Identity

    Identity --> Consumer
```

The representations separate access, ownership and
operation availability.

## 4. Native Type Identity

CNativeObject describes complete native object types
without top-level const or volatile qualification.

Borrowing supports compatible const objects through
ValueView and mutable objects through MutableValueView.

Native identity is represented through C++ RTTI.

Typed access compares native type information before
returning a typed pointer.

Native identity does not establish semantic identity.

Type names, RTTI addresses and type hash codes must not
be treated as portable persistent identifiers.

To associate a native representation with a semantic descriptor,
see [Semantic Types and Representation Extension](representation-extension.md).
A borrowed view alone does not establish that association.

## 5. Borrowed Representations

ValueView provides read-only access to the borrowed object.

MutableValueView provides mutable access to the borrowed
object.

Both representations are non-owning and trivially copyable.

Copying a view copies its reference and native type
information, not the referenced object.

### Access Contracts

| Operation | ValueView | MutableValueView |
| --- | --- | --- |
| Borrow mutable object | Supported | Supported |
| Borrow const object | Supported | Rejected |
| Borrow volatile object | Rejected | Rejected |
| Direct temporary borrowing | Rejected | Rejected |
| Native type inspection | Supported | Supported |
| Compatible typed access | Read-only | Mutable |
| Incompatible typed access | Null pointer | Null pointer |

TryGet performs exact native type checking.

No implicit numeric conversion, inheritance conversion
or array decay is performed by TryGet.

Native arrays retain their type and extent.

Read-only access does not establish deep immutability.

### Mutable Projection

```mermaid
flowchart LR
    Mutable["MutableValueView"]
    Object["Native object"]
    ReadOnly["ValueView"]

    Mutable -->|"Read and write"| Object
    Mutable -->|"AsReadOnly"| ReadOnly
    ReadOnly -->|"Read"| Object
```

A mutable view can explicitly produce a read-only view.

No reverse projection is provided.

Creating a read-only projection does not revoke existing
mutable references.

## 6. Owned Representation

Value establishes exclusive ownership of an object whose
native type is erased from the consumer interface.

The container is movable but not copyable.

The initial implementation uses std::unique_ptr with
a type-specific custom deleter.

The owned object is dynamically allocated and destroyed
through its corresponding native type.

### Storage Architecture

```mermaid
flowchart TD
    Owner["Value"]
    Storage["Exclusive storage"]
    Object["Owned native object"]
    Operations["Static operation metadata"]
    Type["Native type information"]
    Destroy["Destruction operation"]
    Copy["Optional copy operation"]

    Owner --> Storage
    Storage --> Object
    Storage --> Operations

    Operations --> Type
    Operations --> Destroy
    Operations --> Copy
```

Operation metadata is associated with the concrete native
type and the selected operation policy.

The metadata does not require a separate dynamic
allocation for each owned object.

The initial implementation does not use small buffer
optimization.

### Construction

Make constructs a native object without enabling cloning.

MakeCopyable constructs a native object with explicitly
enabled native copy construction.

Compatible non-copyable and non-movable objects may be
constructed directly in owned storage.

Direct ownership of native array types is not provided
by the initial implementation.

The owned type must satisfy the applicable construction
and non-throwing destruction constraints.

The selected native allocation and destruction expressions
must also be valid.

Owning an object containing a pointer or a borrowed view
does not implicitly establish ownership of its referent.

## 7. Optional Operations

Cloning is explicitly enabled when constructing the
owned representation.

Copying the Value container itself remains prohibited.

```mermaid
flowchart TD
    Clone["Clone"]
    Exists{"Contains an object?"}
    Enabled{"Copy operation enabled?"}
    Invalid["InvalidState"]
    Unsupported["operation_not_supported"]
    Copy["Native copy construction"]
    Outcome["Independent owner"]

    Clone --> Exists
    Exists -->|"No"| Invalid
    Exists -->|"Yes"| Enabled
    Enabled -->|"No"| Unsupported
    Enabled -->|"Yes"| Copy
    Copy --> Outcome
```

CanClone indicates operation availability rather than
guaranteed operation success.

Cloning creates a distinct native object and preserves
the enabled copy operation policy.

The native copy constructor determines the semantics
of the copied object.

Cloning does not guarantee recursive deep copying,
independent underlying resources or authority delegation.

Equality, hashing, serialization and conversion are
not mandatory operations of every representation.

## 8. Lifetime and Ownership

The caller must preserve the lifetime of borrowed objects.

A non-empty view does not prove that the referenced
object remains alive.

The initial implementation provides no automatic
borrow tracking or lifetime extension.

### Ownership Transfer

```mermaid
flowchart LR
    Before["Owner A"]
    Object["Native object at stable address"]
    Borrow["Existing borrowed view"]
    After["Owner B"]

    Before -->|"Initial ownership"| Object
    Before -->|"Move"| After
    After -->|"Transferred ownership"| Object
    Borrow --> Object
```

Moving a Value transfers ownership without physically
moving its native object.

Existing references to the transferred object remain
valid while that object remains alive.

### Invalidation

| Operation | Borrowed access |
| --- | --- |
| Read-only projection | Preserved |
| Mutable projection | Preserved |
| Successful clone | Original object remains owned |
| Move construction | Transferred object preserved |
| Move assignment | Transferred object preserved |
| Replacement of destination object | Previous destination borrows invalidated |
| Reset | Object borrows invalidated |
| Owner destruction | Object borrows invalidated |

A moved-from owner is empty after an ordinary transfer
between distinct owners.

Reset is idempotent for an empty owner.

Ownership transfer does not extend the lifetime of
resources referenced by the owned object.

The caller must prevent incompatible concurrent access,
object invalidation and reentrant mutation of an owner
during its operations.

## 9. Errors and Exceptions

| Situation | Outcome |
| --- | --- |
| Empty typed access | Null pointer |
| Incompatible typed access | Null pointer |
| Clone of empty owner | InvalidState |
| Clone without enabled copy operation | operation_not_supported |
| Successful clone | TResult containing a new Value |
| Allocation failure | Native exception |
| Construction failure | Native exception |
| Copy construction failure | Native exception |

The native interface preserves applicable construction
and allocation exceptions.

RAII manages constructed objects and their storage.

Failure of a native copy constructor does not imply
transactional rollback of arbitrary external effects.

## 10. Authority Boundary

Information representation does not independently
establish permission to acquire or use a protected resource.

Read-only projection and type checking are native API
contracts, not hostile-code isolation mechanisms.

Cloning is a representation operation, not an
authorization or delegation operation.

Native type metadata and operation callbacks must remain
valid for the lifetime of their associated representations.

Cross-module ownership, module unloading and external ABI
interoperability require additional qualification.

## 11. Native Object Layouts

The following layouts were observed across all six
ordinary MSVC, GCC and Clang build configurations.

| Type | Size in bytes | Alignment in bytes |
| --- | ---: | ---: |
| ValueView | 16 | 8 |
| MutableValueView | 16 | 8 |
| Value | 16 | 8 |

The same layouts were observed in the three instrumented
test configurations.

The benchmark reference std::unique_ptr of int occupied
eight bytes in the tested Release environments.

Value size excludes its owned object, allocator metadata,
internal object allocations and static operation metadata.

These observations are not portable ABI guarantees.

## 12. Performance Qualification

The development benchmarks are enabled through
UE_BUILD_BENCHMARKS.

The information timing benchmark is available through
the ue_run_information_benchmarks target.

Measurements use separately compiled operation and
measurement translation units.

Interprocedural optimization is disabled.

MSVC uses Release optimization /O2.
GCC and Clang use Release optimization -O3.

Each series contains one warm-up and seven measured batches.

Thirty series produced 210 measured samples.

All measured batch checksums matched their expected values.

### Median Timing Results

All values are expressed in nanoseconds per measured
operation.

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Native typed read | 1.623 | 0.985 | 0.689 |
| Erased typed read | 3.592 | 1.438 | 1.115 |
| Borrow and erased typed read | 2.741 | 1.651 | 0.987 |
| Erased type rejection | 3.553 | 2.288 | 2.648 |
| Native construction and destruction | 34.005 | 7.721 | 7.596 |
| Erased construction and destruction | 37.659 | 9.253 | 8.554 |
| Native clone and destruction | 34.802 | 7.632 | 7.590 |
| Erased clone and destruction | 40.571 | 9.472 | 9.953 |
| Native ownership transfer round trip | 3.462 | 3.032 | 3.169 |
| Erased ownership transfer round trip | 5.417 | 2.930 | 3.820 |

Construction and clone measurements include reading
and destroying the resulting object.

Transfer measurements include two move assignments
and a typed read.

Measurements include loop, checksum and external
function call costs.

The results describe simple integer-based workloads
with predictable native types and repeated access.

They do not establish complete dynamic invocation
performance or general superiority of one toolchain.

## 13. Allocation Qualification

The information allocation benchmark is available through
the ue_run_information_allocation_benchmarks target.

The three toolchains passed the positive instrumentation
control.

Thirty allocation measurement series were executed,
with 1000 measured iterations per series.

The following results were identical across all three
toolchains.

| Operation | Allocations per operation | Requested bytes | Deallocations |
| --- | ---: | ---: | ---: |
| Native typed read | 0 | 0 | 0 |
| Erased typed read | 0 | 0 | 0 |
| Borrow and erased typed read | 0 | 0 | 0 |
| Erased type rejection | 0 | 0 | 0 |
| Native construction and destruction | 1 | 4 | 1 |
| Erased construction and destruction | 1 | 4 | 1 |
| Native clone and destruction | 1 | 4 | 1 |
| Erased clone and destruction | 1 | 4 | 1 |
| Native ownership transfer round trip | 0 | 0 | 0 |
| Erased ownership transfer round trip | 0 | 0 | 0 |

No additional ordinary C++ allocation was observed
relative to the corresponding native reference operation.

The measurement covers the instrumented ordinary global
allocation paths in the measuring thread.

Aligned allocations, allocator metadata, fragmentation,
runtime-internal allocation mechanisms and other threads
are not comprehensively measured.

## 14. Optimization Policy

No production optimization is currently justified by
the measured workloads alone.

The initial implementation preserves compact containers,
explicit ownership and stable object addresses.

Future storage optimizations must preserve applicable
lifetime and address stability guarantees.

No mandatory registry, reference counting mechanism
or synchronization infrastructure is introduced.

## 15. Behavioral Qualification

The information test executable contains 22 behavioral
scenarios and additional compile-time constraints.

| Group | Scenarios |
| --- | ---: |
| Read-only borrowed representation | 7 |
| Mutable borrowed representation | 4 |
| Owned representation | 5 |
| Lifetime and optional operations | 6 |
| Total | 22 |

The scenarios cover native and custom objects, arrays,
type rejection, non-copyable and non-movable objects,
ownership transfer, cloning, construction failure,
copy failure and extended alignment.

Fifty targeted ordinary CTest executions succeeded
during incremental development and test correction.

The independent SDK consumer verifies borrowed and
owned dynamic representations, checked access and cloning.

### Integrated Local Qualification

The complete local qualification succeeded across twelve
build configurations.

| Environment | CTest | Duration |
| --- | ---: | ---: |
| MSVC Debug | 24/24 | 5.40 s |
| MSVC Release | 24/24 | 4.99 s |
| GCC Debug | 26/26 | 2.25 s |
| GCC Release | 26/26 | 1.94 s |
| Clang Debug | 26/26 | 2.47 s |
| Clang Release | 26/26 | 2.37 s |
| MSVC without application | 8/8 | 3.26 s |
| GCC without application | 8/8 | 1.56 s |
| Total | 168/168 | 24.24 s |

Configurations without tests and library-only
configurations also succeeded.

### Distribution Qualification

| Toolchain | Runtime bytes | SDK bytes | Complete bytes |
| --- | ---: | ---: | ---: |
| MSVC | 32689 | 84961 | 238419 |
| GCC | 22634 | 19498 | 140746 |
| Clang | 21075 | 18257 | 138585 |

The Runtime, SDK and Complete profiles contain
5, 18 and 39 installed files respectively.

Eleven development archives were qualified, including
two SDK archives generated from library-only builds.

All 24 standalone archive scenarios and eight
independent SDK archive consumers succeeded.

These measurements describe the local development
qualification and not the original published
version 0.1.0 artifacts.

Subsequent documentation changes may affect archive sizes.

## 16. Instrumented Diagnostics

| Environment | Diagnostics | Tests | Duration |
| --- | --- | ---: | ---: |
| MSVC | ASan | 1/1 | 0.11 s |
| GCC | ASan, UBSan, LSan | 1/1 | 0.02 s |
| Clang | ASan, UBSan, LSan | 1/1 | 0.01 s |

No sanitizer diagnostic was reported in these executions.

The qualification covers the information test executable.

The independent installed SDK consumer was not
instrumented by these configurations.

Successful diagnostics do not establish complete memory
safety or the absence of all undefined behavior.

## 17. Technical Decisions

| ID | Decision |
| --- | --- |
| DI-28-01 | Preserve coexistence of native and dynamic representations. |
| DI-28-02 | Support an open and user-extensible type model. |
| DI-28-03 | Distinguish native and semantic identities with explicit associations. |
| DI-28-04 | Make ownership and borrowing explicit, with sharing when justified. |
| DI-28-05 | Use proportionate storage and justify optimizations through measurements. |
| DI-28-06 | Expose optional operations according to applicable type guarantees. |

The initial implementation realizes the native storage,
access and ownership responsibilities of these decisions.

Task 032 extends this foundation with semantic identities,
versioned descriptors, explicit native associations and
optional content validation.

See [Semantic Types and Representation Extension](representation-extension.md).

Additional representation mechanisms and explicit shared
ownership mechanisms remain subject to subsequent
implementation requirements.

## 18. Qualification Traceability

Task 031 provides additional evidence for:

- Q-01: Native typed interaction.
- Q-02: Dynamic representation and custom native types.
- Q-04: Ownership, borrowing and lifetime.
- Q-26: External native SDK integration.
- Q-30: Performance and resource efficiency.

The complete qualification of Q-02 and Q-30 remains
subject to their applicable milestone requirements.

Task 031 does not establish semantic representation
interoperability, dynamic contract resolution or
authorized generic invocation.

## 19. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Native Resource and Lifetime Semantics](native-resources.md)
- [Typed Results and Native Contracts](native-results.md)
- [Native Foundation Qualification](native-foundation-qualification.md)
- [SDK Integration](sdk-integration.md)
