# Native Resource and Lifetime Semantics

## 1. Purpose

This document establishes the initial native resource and
lifetime contracts validated by Task 024.

It complements the fundamental error semantics, native
result contracts and operational architecture.

The initial implementation directly reuses native C++
mechanisms without introducing unnecessary resource wrappers
or management infrastructure.

## 2. Resource Semantics

A resource represents an entity that can be accessed,
observed, used or manipulated according to applicable
contracts.

Resource representations may include:

- Native values and objects.
- References and pointers.
- Native system handles.
- Opaque representations.
- Physical and virtual resources.
- Local and remote references.
- Specialized and custom representations.

No universal resource base class or closed resource type
enumeration is required.

## 3. Semantic Separation

Resource contracts distinguish the following responsibilities.

| Responsibility | Meaning |
| --- | --- |
| Identity | Distinction of the represented entity |
| Ownership | Responsibility for resource management |
| Access | Mechanism through which the resource is used |
| Authority | Permission to perform protected behavior |
| Validity | Conditions under which access remains applicable |
| Lifetime | Period during which the resource or representation remains valid |

These responsibilities may be represented separately or
combined when justified by the applicable contract.

```mermaid
flowchart TD
    Resource["Resource contract"]

    Resource --> Identity["Identity"]
    Resource --> Ownership["Ownership"]
    Resource --> Access["Access"]
    Resource --> Authority["Authority"]
    Resource --> Validity["Validity"]
    Resource --> Lifetime["Lifetime"]
```

Possession of a reference does not automatically establish
ownership, authority or continued resource availability.

## 4. Native Mechanisms

Existing C++ mechanisms should be preferred when they
sufficiently express the required semantics.

| Mechanism | Representative responsibility |
| --- | --- |
| Value-owned object | Direct ownership |
| std::unique_ptr | Exclusive ownership |
| std::shared_ptr | Shared ownership |
| std::weak_ptr | Weak observation |
| Reference | Non-nullable borrowing |
| Pointer | Potentially nullable borrowing |
| std::span | Borrowed contiguous sequence |
| std::string_view | Borrowed textual sequence |
| Native RAII object | Specialized resource ownership |
| Native synchronization guard | Scoped synchronization ownership |

Specialized resource mechanisms remain permitted when
existing facilities do not provide the necessary guarantees.

No additional wrapper is required solely to standardize
the representation of otherwise compatible native resources.

## 5. Ownership

### 5.1. Direct Ownership

Resources may be directly owned through native values and
objects.

Direct ownership should be preferred when appropriate for
the resource contract.

The object lifetime and applicable destruction semantics
determine resource release.

### 5.2. Exclusive Ownership

Exclusive ownership establishes a single responsible owner.

Ownership transfer must preserve the applicable resource
and lifetime guarantees.

Moved-from representations remain subject to their own
contracts.

```mermaid
flowchart LR
    OwnerA["Original owner"]
    Transfer["Ownership transfer"]
    OwnerB["New owner"]
    Resource["Owned resource"]

    OwnerA --> Transfer
    Transfer --> OwnerB
    OwnerB --> Resource
```

Exclusive ownership should be preferred over shared
ownership when shared ownership is not required.

### 5.3. Shared Ownership

Shared ownership is permitted when multiple independent
owners must maintain the lifetime of a resource.

Its additional management and resource costs must be
justified by actual requirements.

Weak observations may be used when access to shared
ownership must remain conditional on resource lifetime.

A weak observation does not independently maintain the
lifetime of the managed object.

Shared ownership does not automatically establish thread
safety for the managed object.

Ownership cycles must be avoided or explicitly managed.

## 6. Borrowing

Borrowed representations provide access without necessarily
transferring ownership or extending resource lifetime.

Their contracts must establish applicable requirements
concerning:

- Validity and lifetime.
- Nullability.
- Mutability.
- Storage stability.
- Concurrent access.
- Invalidation conditions.
- Retention beyond the current invocation.

Borrowed access must not continue beyond its established
validity.

```mermaid
flowchart TD
    Owner["Resource owner"]
    Resource["Live resource"]
    Borrower["Borrowed reference or view"]

    Owner -->|Maintains lifetime| Resource
    Borrower -.->|Conditional access| Resource
```

Native references, pointers and views do not provide
general automatic detection of dangling references.

Asynchronous retention requires an applicable lifetime
guarantee rather than an assumption that borrowed
representations remain valid.

## 7. Validity and Invalidation

Resource validity depends on the applicable representation
and behavior contract.

Invalidation may result from:

- Resource destruction.
- Explicit resource release.
- Storage reallocation.
- Representation replacement.
- External resource state changes.
- Concurrent modification.
- Extension unloading.
- Other contract-specific conditions.

Authority revocation may independently prohibit access
even when the resource representation remains valid.

A non-null representation is not sufficient evidence of
resource validity or authorization.

The engine must use appropriate validation and lifetime
mechanisms according to the actual guarantees required.

## 8. Resource Release

Resources should be managed through appropriate RAII
mechanisms whenever possible.

Automatic destruction should release owned resources
according to their applicable contracts.

Explicit finalization must be available when release
errors or completion guarantees need to be observed.

A destructor alone does not provide a general mechanism
for reporting resource release failures to its caller.

Resource destruction, release requests and confirmed
external effects must not be treated as universally
equivalent operations.

## 9. Resource Identity

Independent resource identifiers should be introduced when
required by actual contracts.

Native address or handle equality may be sufficient within
specific lifetime and identity scopes.

Addresses and native handle values must not be assumed to
provide persistent or globally unique resource identity.

Resource identity must remain distinct from location,
access mechanisms and authority.

No global resource registry is required by the initial
native resource mechanism.

## 10. Representative Native Resource

The initial tests use a real local file generated by CMake
inside each build directory.

The file contains deterministic test data and does not
depend on personal files or external services.

The resource is represented using std::ifstream.

Its acquisition result is represented by
TResult<std::ifstream>.

The test implementation demonstrates:

- Successful acquisition of a file resource.
- Ownership through the native stream object.
- Transfer of ownership.
- Borrowed access to the stream and destination buffer.
- Successful reading of known content.
- Explicit failure for an incomplete read.
- Explicit file closure.
- Rejection of reading a closed stream.

```mermaid
flowchart TD
    Acquire["Acquire file"]
    Owner["TResult containing an owned stream"]
    Transfer["Transfer stream ownership"]
    Borrow["Borrow stream and destination buffer"]
    Read["Read fixture content"]
    Incomplete["Incomplete read failure"]
    Close["Explicit close"]
    Reject["Reject access to closed resource"]

    Acquire --> Owner
    Owner --> Transfer
    Transfer --> Borrow
    Borrow --> Read
    Read --> Incomplete
    Incomplete --> Close
    Close --> Reject
```

The file acquisition and reading functions are internal
test implementations.

They are not public engine file access capabilities.

Their error mapping is intentionally limited to the
representative test contract.

An unsuccessful read may have modified its destination
buffer or advanced the stream position.

A failed result does not imply the absence of effects.

## 11. Authority and Protection

Ownership, borrowing and validity do not establish
authorization to perform protected behavior.

Public protected resource operations must enforce the
applicable authority contract before performing protected
effects.

The native resource tests operate on a controlled fixture
within a trusted test environment.

They do not establish security isolation, filesystem
confinement or a general file authorization mechanism.

For an operation that needs a resource, distinguish the lifetime of
the object from the caller's right to use it. See [file read access](initial-authority.md)
for the trusted host's direct grant and [authority enforcement](authority-enforcement.md)
for mediated effects. Neither mechanism isolates arbitrary in-process code.

## 12. Resource Characteristics

The initial implementation introduces:

- No proprietary resource wrapper.
- No mandatory resource base class.
- No global resource manager.
- No global resource registry.
- No additional production C++ source file.
- No external dependency.

The following object sizes were measured during Task 024
local validation.

All values are expressed in bytes.

| Representation | MSVC Debug | MSVC Release | GCC Debug | GCC Release | Clang Debug | Clang Release |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| int* | 8 | 8 | 8 | 8 | 8 | 8 |
| std::unique_ptr<int> | 8 | 8 | 8 | 8 | 8 | 8 |
| std::shared_ptr<int> | 16 | 16 | 16 | 16 | 16 | 16 |
| std::weak_ptr<int> | 16 | 16 | 16 | 16 | 16 | 16 |
| std::span<int> | 16 | 16 | 16 | 16 | 16 | 16 |
| std::span<int, 3> | 8 | 8 | 8 | 8 | 8 | 8 |
| std::ifstream | 272 | 272 | 520 | 520 | 520 | 520 |
| TResult<std::ifstream> | 280 | 280 | 528 | 528 | 528 | 528 |

All 48 measured representation and configuration
combinations reported an alignment of 8 bytes.

The measured result containing an input file stream
occupies eight additional bytes compared with the
corresponding native stream object.

These measurements describe the tested environments
rather than portable layout guarantees.

They exclude separately allocated objects, ownership
control blocks, internal buffers, operating system
resources and other external storage.

Allocation frequency, execution latency and total
resource consumption have not been independently
benchmarked.

## 13. Validation

The initial resource test executable provides the following
runtime checks.

| Test group | Checks |
| --- | ---: |
| Borrowed buffer | 4 |
| Exclusive ownership | 7 |
| Shared ownership | 6 |
| Native file resource | 10 |
| Total | 27 |

The exclusive ownership tests use an instrumented object
to verify destruction and ownership transfer behavior.

The native file resource tests verify explicit stream
closure and rejection of subsequent reading.

Automatic release of the underlying operating system file
handle is not independently instrumented.

Eight native representations are measured in each local
configuration.

Local validation succeeded using MSVC, GCC and Clang
in Debug and Release configurations.

The existing version, error and result tests also remained
successful.

The complete local CTest inventory produced 24 successful
test executions across six configurations.

## 14. Qualification Status

Task 024 establishes the initial reusable native resource
and lifetime semantics.

Qualification scenario Q-04 concerns an owned resource
and a borrowed reference.

The resource tests provide initial evidence for this
scenario.

Complete qualification requires integration into a usable
engine behavior and validation of the applicable contracts.

The following responsibilities remain outside the scope
of this initial increment:

- Public protected file access.
- Complete resource identity and discovery.
- Cross-boundary lifetime management.
- Remote resource lifetime management.
- General concurrency qualification.
- Effective isolation and authority enforcement.
- Complete quantitative resource qualification.

## 15. Technical Decisions

| ID | Decision |
| --- | --- |
| RL-21-01 | Prefer RAII and existing native resource mechanisms before proprietary abstractions. |
| RL-21-02 | Permit value, reference, handle, opaque and custom resource representations. |
| RL-21-03 | Distinguish resource identity, ownership, access, authority, validity and lifetime. |
| RL-21-04 | Prefer direct or exclusive ownership and use shared ownership when justified. |
| RL-21-05 | Explicitly establish validity conditions for borrowed references and views. |
| RL-21-06 | Release resources according to their contracts and provide explicit finalization when release errors must be observed. |
| RL-21-07 | Introduce independent resource identifiers only when required by applicable contracts. |
| RL-21-08 | Permit specialized and custom resource mechanisms without imposing a universal base class. |
| RL-21-09 | Introduce no proprietary resource wrapper, registry or manager without a demonstrated requirement. |
| RL-21-10 | Keep ownership and validity distinct from authorization. |
| RL-21-11 | Use controlled local file reading as the first representative integrated functional increment. |
| RL-21-12 | Validate ownership, transfer, borrowing, applicable invalidation and release across the supported configurations. |

## 16. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Fundamental Error Semantics](error-semantics.md)
- [Typed Results and Native Contracts](native-results.md)
