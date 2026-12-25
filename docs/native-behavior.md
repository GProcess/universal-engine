# Native Behavior and Invocation

## 1. Purpose

This document establishes the initial native behavior and
invocation contracts implemented by Task 025.

It complements the fundamental error, result, resource and
lifetime semantics.

The implementation demonstrates actual native behavior
without introducing a mandatory dispatcher, execution
scheduler or proprietary callable abstraction.

## 2. Behavior Semantics

The architecture distinguishes the following responsibilities.

| Responsibility | Meaning |
| --- | --- |
| Capability | Available possibility within an environment |
| Operation | Contractually defined behavior |
| Implementation | Particular realization of behavior |
| Binding | Association with a compatible implementation |
| Invocation | Request to realize behavior |
| Execution | Actual realization of behavior |
| Outcome | Known result of execution |
| Effect | Consequence of behavior |

These responsibilities do not require independent runtime
objects when native language mechanisms sufficiently
express their semantics.

```mermaid
flowchart TD
    Capability["Capability"]
    Operation["Operation contract"]
    Implementation["Compatible implementation"]
    Invocation["Invocation"]
    Execution["Execution"]
    Outcome["Outcome"]
    Effect["Effect"]

    Capability --> Operation
    Operation --> Implementation
    Implementation --> Invocation
    Invocation --> Execution
    Execution --> Outcome
    Execution --> Effect
```

## 3. Native Behavior Representation

Existing C++ mechanisms should be preferred when they
satisfy the applicable behavior contracts.

Representative mechanisms include:

- Free functions.
- Member functions.
- Static member functions.
- Lambda expressions.
- Callable objects.
- Function pointers.
- Member pointers.
- Function templates.
- Virtual functions.
- Type-erased callable representations.
- Specialized native mechanisms.

No mandatory callable base class or universal runtime
behavior representation is required.

Specialized, polymorphic and dynamic mechanisms remain
permitted when justified by actual requirements.

## 4. Native Invocation

### 4.1. Direct Invocation

Direct invocation should be preferred when it satisfies
the required contracts and guarantees.

```mermaid
flowchart LR
    Caller["Native caller"]
    Behavior["Compatible behavior"]
    Outcome["Typed outcome"]

    Caller -->|Direct invocation| Behavior
    Behavior --> Outcome
```

Direct invocation does not require:

- Dynamic registration.
- Runtime capability resolution.
- Mandatory argument serialization.
- A proprietary invocation object.
- A global execution context.
- A mandatory dispatcher.

Applicable authority and security guarantees must remain
valid regardless of the invocation mechanism.

### 4.2. Generic Invocation

Generic native invocation may use std::invoke and
standard callable constraints.

The std::invocable concept can establish whether a
callable expression is valid for specified argument types.

Invocability does not establish semantic correctness,
authorization, resource validity or acceptable effects.

No proprietary wrapper is required solely to reproduce
the behavior of std::invoke.

### 4.3. Execution Model

The initial behavior implementation is synchronous.

It executes in the calling thread without introducing an
additional execution scheduler.

The SDK also provides an [execution lifecycle](execution-lifecycle.md),
[asynchronous completion](asynchronous-completion.md) and
[cooperative cancellation and deadlines](cancellation-temporal-semantics.md).
A completion channel lets a producer publish an outcome for an observer.
Creating the channel starts no worker. A timeout ends a wait without
stopping the underlying work. These mechanisms do not change the
synchronous contract of `ReadUpTo`.

Synchronous invocation does not imply bounded execution
time or absence of blocking.

## 5. Representative Native Behavior

The initial production behavior is ReadUpTo.

Its internal declaration is located in:

`src/behavior/ReadUpTo.hpp`

Its implementation is located in:

`src/behavior/ReadUpTo.cpp`

The behavior belongs to the ue::behavior namespace.

```cpp
[[nodiscard]] TResult<std::size_t> ReadUpTo(
    std::istream& input,
    std::span<char> destination);
```

ReadUpTo performs a synchronous input operation bounded
by the size of the supplied destination.

It returns the number of characters successfully
extracted or an explicit error.

For binary input sources, the extracted characters
represent bytes.

The behavior is compiled into ue_core and remains an
internal implementation facility.

It is not currently part of the public C++ SDK.

## 6. Resource and Lifetime Contract

The input stream is borrowed through a native reference.

The destination storage is borrowed through a mutable
contiguous view.

The caller must ensure that:

- The input stream remains alive and valid.
- The destination refers to valid writable storage.
- Both borrowed representations remain valid throughout
  the invocation.
- Concurrent access does not violate applicable resource
  and synchronization contracts.
- The source satisfies the expected stream semantics.

ReadUpTo does not acquire ownership of either resource.

It does not retain the supplied reference or destination
view after returning.

The behavior does not introduce an additional explicitly
allocated destination buffer.

The input stream and its underlying implementation may
perform their own allocations and resource operations.

```mermaid
flowchart TD
    Owner["Caller and resource owners"]
    Stream["Borrowed input stream"]
    Buffer["Borrowed destination storage"]
    Behavior["ReadUpTo"]
    Result["TResult of size_t"]

    Owner --> Stream
    Owner --> Buffer
    Stream --> Behavior
    Buffer --> Behavior
    Behavior --> Result
```

## 7. Result Contract

### 7.1. Successful Outcomes

A successful result contains the number of characters
extracted by the operation.

The returned count does not exceed the destination size
when the source satisfies its applicable stream contract.

| Situation | Successful result |
| --- | --- |
| Empty destination | Zero |
| Complete read | Destination size |
| Short read reported as end of stream | Actual extracted count |
| Existing EOF state without badbit | Zero |

A partial read reported as end of stream is a successful
outcome.

A result containing zero is not necessarily a failure.

An empty destination produces an immediate successful
result without inspecting or modifying the stream.

For a nonempty destination, the stream exception mask
must be disabled.

### 7.2. Failed Outcomes

| Condition | Error |
| --- | --- |
| Destination size is not representable by streamsize | std::errc::value_too_large |
| Unsupported stream exception mask | std::errc::invalid_argument |
| Existing bad stream state | std::errc::io_error |
| Existing fail state without EOF or badbit | EErrorCode::InvalidState |
| Read produces badbit | std::errc::io_error |
| Read produces failbit without EOF | std::errc::io_error |

All explicit failures produced by ReadUpTo contain a
nonzero error code.

The implementation does not attempt to preserve every
possible native error cause.

### 7.3. Outcome and Effect Separation

An unsuccessful result does not guarantee that the
operation produced no effects.

The destination may have been partially modified.

The stream position or stream state may have changed.

ReadUpTo does not perform rollback of these effects.

The failure alternative does not currently report a
partial extraction count.

Specialized outcome representations may be introduced
when a contract requires both an error and information
about partial effects.

## 8. Processing Order

The implementation follows the validation and execution
order represented below.

```mermaid
flowchart TD
    Start["ReadUpTo"]
    Empty{"Empty destination?"}
    Size{"Size representable?"}
    Mask{"Exception mask disabled?"}
    Bad{"Stream has badbit?"}
    End{"Stream has eofbit?"}
    Fail{"Stream has failbit?"}
    Read["Read requested character count"]
    ReadError{"Badbit or failbit without EOF?"}
    Zero["Success: zero"]
    Count["Success: extracted count"]
    SizeError["Failure: value_too_large"]
    ArgumentError["Failure: invalid_argument"]
    IoError["Failure: io_error"]
    StateError["Failure: InvalidState"]

    Start --> Empty
    Empty -->|Yes| Zero
    Empty -->|No| Size
    Size -->|No| SizeError
    Size -->|Yes| Mask
    Mask -->|No| ArgumentError
    Mask -->|Yes| Bad
    Bad -->|Yes| IoError
    Bad -->|No| End
    End -->|Yes| Zero
    End -->|No| Fail
    Fail -->|Yes| StateError
    Fail -->|No| Read
    Read --> ReadError
    ReadError -->|Yes| IoError
    ReadError -->|No| Count
```

The empty destination case takes precedence over
all stream state and configuration checks.

For nonempty destinations, an existing badbit takes
precedence over an existing eofbit.

The implementation does not silently clear stream
state or modify the stream exception mask.

## 9. Stream Semantics and Limitations

ReadUpTo uses the standard unformatted input mechanism
provided by std::istream::read.

The returned extraction count is obtained from gcount
after an actual successful or EOF-limited read.

Early returns do not reset the stream's previous
extraction count.

End-of-stream handling follows the state reported by
the stream abstraction.

A short extraction reported as EOF does not independently
prove permanent exhaustion of an underlying custom
or externally changing source.

ReadUpTo does not guarantee:

- Nonblocking execution.
- A bounded execution duration.
- Absence of internal allocations.
- Absence of all exceptions.
- Transactional input or destination modification.
- Detailed operating system error preservation.
- General concurrency safety.
- Automatic recovery from invalid stream states.

The behavior is not declared noexcept.

Input operations may also trigger effects associated
with the underlying stream implementation or a tied
output stream.

## 10. Compatible Resource Sources

The same production behavior is exercised using:

- A memory-backed std::istringstream.
- A custom std::streambuf.
- A local file represented by std::ifstream.

```mermaid
flowchart TD
    Memory["Memory-backed stream"]
    Custom["Custom stream buffer"]
    File["Local file stream"]
    Contract["Compatible native stream interface"]
    Behavior["ReadUpTo"]
    Result["Typed outcome"]

    Memory --> Contract
    Custom --> Contract
    File --> Contract
    Contract --> Behavior
    Behavior --> Result
```

This demonstrates reuse across compatible resource
implementations without introducing a proprietary
resource or behavior abstraction.

The test file is the deterministic fixture generated
by CMake during Task 024.

The production behavior does not depend on that
fixture or the test infrastructure.

## 11. Authority and Protected Effects

ReadUpTo does not acquire file resources or resolve
filesystem paths.

It operates on a stream supplied by its caller.

Possession of a stream reference does not independently
establish authorization.

Protected public operations must enforce the applicable
authority requirements before acquiring or using protected
resources.

ReadUpTo remains internal until the applicable public
behavior contracts and protections are established.

```mermaid
flowchart TD
    Caller["Public operation caller"]
    Authority["Applicable authority enforcement"]
    Acquire["Authorized resource acquisition"]
    Behavior["ReadUpTo"]
    Outcome["Typed outcome"]

    Caller --> Authority
    Authority -->|Permitted| Acquire
    Authority -->|Denied| Outcome
    Acquire --> Behavior
    Behavior --> Outcome
```

Task 026 implemented the direct path in [Initial Authority](initial-authority.md).
The trusted host calls `GrantFileRead` to open a binary stream.
`FileReadAccess::Read` checks that the stream is open before calling
`ReadUpTo`. A closed capability rejects the read. The separate
[mediated invocation path](authority-enforcement.md) checks declared
effects and grants. The diagram does not imply a policy check inside
`ReadUpTo`.

Private headers and internal implementation namespaces
are not security isolation boundaries against hostile
native code.

## 12. Implementation Characteristics

Task 025 introduces:

- One internal behavior declaration.
- One production behavior implementation.
- One behavior test executable.
- No new public header.
- No mandatory dispatcher.
- No global resource or invocation registry.
- No additional execution scheduler.
- No proprietary stream abstraction.
- No new external dependency.

The implementation is compiled into the existing ue_core
static library.

It supports compilation independently of the test
infrastructure.

No execution latency, allocation frequency or total
resource consumption guarantee is established by this
initial validation.

## 13. Validation

The initial behavior test executable provides the following
runtime checks.

| Test group | Checks |
| --- | ---: |
| Complete read | 4 |
| Partial read and end of stream | 6 |
| Empty destination | 5 |
| Failed states | 5 |
| Input failure | 2 |
| Generic invocation | 4 |
| File integration | 5 |
| Total | 31 |

One compile-time assertion establishes invocability of the
representative behavior using the expected native argument
types.

The binary input test includes an embedded null character.

The custom input source simulates a failure during
stream extraction.

The file integration test exercises actual resource
acquisition, borrowed access, behavior invocation and
explicit resource release.

Local validation succeeded across the following
configurations.

| Environment | Build | CTest |
| --- | --- | --- |
| Windows MSVC Debug | Passed | 5/5 |
| Windows MSVC Release | Passed | 5/5 |
| Linux GCC Debug | Passed | 5/5 |
| Linux GCC Release | Passed | 5/5 |
| Linux Clang Debug | Passed | 5/5 |
| Linux Clang Release | Passed | 5/5 |
| Windows MSVC without tests | Passed | Not applicable |
| Linux GCC without tests | Passed | Not applicable |

The complete local validation produced eight successful
builds and 30 successful CTest executions.

The existing error, result and resource layout measurements
remained unchanged.

The destination size representability check is present
in the implementation but is not directly exercised by
the initial tests.

Invalid borrowed representations must not be constructed
solely to exercise this branch.

## 14. Qualification Status

Task 025 provides additional concrete evidence for:

- Q-01: Direct native invocation using C++ types.
- Q-04: Owned resource and borrowed reference.

The behavior is implemented in the production library
rather than exclusively within the test executable.

Complete qualification requires the applicable public
integration, authority guarantees and milestone-level
validation.

No public protected file access capability is introduced
by this increment.

## 15. Technical Decisions

| ID | Decision |
| --- | --- |
| NB-22-01 | Reuse functions, methods, lambdas, callable objects and other compatible native behavior mechanisms. |
| NB-22-02 | Prefer direct invocation when it satisfies applicable contracts and guarantees. |
| NB-22-03 | Reuse std::invoke and standard callable constraints without introducing a redundant wrapper. |
| NB-22-04 | Distinguish capability, operation, implementation, invocation, execution, outcome and effects. |
| NB-22-05 | Express parameters, constraints, results, errors and guarantees through appropriate native C++ mechanisms. |
| NB-22-06 | Begin with synchronous execution without imposing an execution scheduler or global context. |
| NB-22-07 | Permit specialized, polymorphic and dynamic behavior mechanisms when justified. |
| NB-22-08 | Implement ReadUpTo as an internal bounded native stream reading mechanism. |
| NB-22-09 | Borrow the stream and destination without transferring ownership or retaining them after invocation. |
| NB-22-10 | Distinguish successful partial reads, end of stream, errors and potentially completed effects. |
| NB-22-11 | Introduce no public file acquisition operation before the applicable protections of Task 026 are established. |
| NB-22-12 | Validate direct and generic invocation, contracts, errors and representative effects across supported configurations. |

## 16. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Fundamental Error Semantics](error-semantics.md)
- [Typed Results and Native Contracts](native-results.md)
- [Native Resource and Lifetime Semantics](native-resources.md)
