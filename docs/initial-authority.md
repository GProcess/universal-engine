# Initial Authority and Protected Access

## 1. Purpose

This document establishes the initial operational authority
mechanism implemented by Task 026.

It complements the fundamental error, result, resource,
lifetime, behavior and invocation contracts.

The implementation demonstrates controlled resource access
through an explicitly granted native capability.

It does not impose a universal authorization model.

## 2. Authority Semantics

The architecture distinguishes the following responsibilities.

| Concept | Responsibility |
| --- | --- |
| Principal | Entity associated with security authority |
| Identity | Verifiable identity where required |
| Authentication | Verification of identity |
| Authority | Effectively held power |
| Permission | Permitted operation or effect |
| Scope | Applicable authority boundaries |
| Policy | Authorization rules |
| Grant | Explicit assignment of authority |
| Delegation | Controlled transfer of authority |
| Restriction | Reduction of authority |
| Revocation | Withdrawal of authority |
| Enforcement | Effective application of protections |

These responsibilities do not require independent runtime
objects when existing mechanisms sufficiently establish
the applicable guarantees.

The architecture permits capability-based, discretionary,
mandatory, role-based, attribute-based, relationship-based
and specialized authorization mechanisms.

No single policy model is imposed on all engine operations.

## 3. Initial Trust Boundary

The initial trusted execution boundary includes:

- Universal Engine.
- The approved native application host.
- Native code explicitly trusted by that host.

The trusted host is responsible for legitimately establishing
the initial authority available to its consumers.

The initial implementation does not authenticate external
principals or isolate mutually distrustful native components.

```mermaid
flowchart TD
    subgraph Trusted["Trusted native execution boundary"]
        Host["Trusted application host"]
        Grant["Authority issuance"]
        Access["Granted access capability"]
        Engine["Controlled engine behavior"]

        Host --> Grant
        Grant --> Access
        Access --> Engine
    end

    Untrusted["Untrusted integration"]

    Untrusted --> Refusal["Not admitted without effective isolation"]
```

Native code executing in the same process is not confined
by C++ access specifiers, namespaces or logical engine
permissions alone.

The initial mechanism must not be presented as a sandbox
against hostile native code.

## 4. Initial Authority Mechanism

Task 026 establishes a specialized capability-based
resource access mechanism.

The implementation separates:

- Trusted authority issuance.
- Possession of granted authority.
- Invocation using that authority.
- Transfer of authority.
- Release of held authority.

The capability contains the native resource directly.

No independent permission flag is required.

The initial authority state is derived from the native
file association held by the capability.

## 5. Public Interface

The public interface is declared in:

`include/ue/authority/FileReadAccess.hpp`

Its implementation is located in:

`src/authority/FileReadAccess.cpp`

The interface belongs to the `ue::authority` namespace.

The trusted host issuance operation is:

```cpp
[[nodiscard]] TResult<FileReadAccess> GrantFileRead(
    const std::filesystem::path& path);
```

The capability exposes:

```cpp
[[nodiscard]] bool IsValid() const;

[[nodiscard]] TResult<std::size_t> Read(
    std::span<char> destination);

[[nodiscard]] TResult<void> Close();
```

The capability supports default construction, move
construction, move assignment and destruction.

Copy construction and copy assignment are prohibited.

Direct construction of valid access from a filesystem
path or native input stream is not exposed.

The native file stream remains privately owned by
the capability.

### Installed API reference

Include `ue/authority/FileReadAccess.hpp` and link ue::core. The path
passed to GrantFileRead is borrowed for acquisition only, not retained
as a reopening policy.

| Declaration | Current contract |
| --- | --- |
| GrantFileRead(path) | Returns TResult<FileReadAccess>; empty paths and embedded native NUL are invalid_argument, an unsuccessful open is io_error. A successful result owns the binary input stream. |
| FileReadAccess() | Initially holds no file. |
| Move construction and assignment | Transfer the standard input stream's ownership; copying is deleted. Assignment may replace a previously held stream. |
| IsValid() const | Observes is_open, not the stream's EOF/error state or a fresh host authorization decision. |
| Read(span of char) | Refuses absent access with permission_denied; otherwise reads at most the destination size from the current stream position and returns the confirmed byte count. |
| Close() | Refuses absent access with permission_denied; clears stream state and closes, reporting io_error if closure fails. |
| Destruction | Releases the owned stream through RAII; use Close when a reported closure result is required. |

The Read helper accepts an empty destination on valid access, rejects
a size outside streamsize as value_too_large, and returns zero at EOF.
An existing non-EOF fail state is InvalidState; a bad stream or failed
non-EOF read is io_error. Failure is not a promise that the destination
or file position is unchanged. Caller storage must remain valid during
the operation. These calls are not declared noexcept; no concurrent
access or revocation synchronization is provided by this capability.
The host remains responsible for native acquisition policy.

## 6. Authority Issuance

GrantFileRead is an operation reserved contractually
for the trusted host.

The host must establish that opening the requested
resource is legitimate within its applicable policy.

The function validates the supplied path representation
and attempts to acquire the native resource.

The file is opened for binary input.

A successful acquisition establishes a specialized
read-access capability.

An unsuccessful acquisition does not return a valid
capability.

```mermaid
flowchart TD
    Host["Trusted host approves resource acquisition"]
    Grant["GrantFileRead"]
    Validate{"Path representation valid?"}
    Open["Open native input stream"]
    Acquired{"Acquisition successful?"}
    Access["Granted FileReadAccess"]
    Invalid["Failure: invalid_argument"]
    IoError["Failure: io_error"]

    Host --> Grant
    Grant --> Validate
    Validate -->|No| Invalid
    Validate -->|Yes| Open
    Open --> Acquired
    Acquired -->|Yes| Access
    Acquired -->|No| IoError
```

The issuance function is not itself an authentication
mechanism or an independent policy engine.

Trusted native code with access to GrantFileRead may
request additional authority.

Future untrusted integrations must not receive unrestricted
access to trusted issuance operations.

## 7. Authority Scope

The initial capability grants access to one acquired
native file resource.

Its public behavior is restricted to:

- Inspecting whether access is currently held.
- Reading from the associated resource.
- Transferring the capability.
- Releasing the held access.

The capability does not expose:

- File writing.
- Arbitrary path selection during reading.
- Reopening the associated resource.
- Replacement of the underlying stream through a public
  resource accessor.
- Permission escalation.

Move assignment may replace the held capability with
another capability that has already been legitimately
granted.

The specialized interface does not prevent trusted native
code from independently using operating system facilities.

## 8. Resource Binding

Authority is associated with the acquired native resource
rather than a reusable authorization for a path string.

The path is used during initial resource acquisition.

Subsequent reads use the existing native stream without
resolving the filesystem path again.

This avoids introducing a separate path resolution step
for each invocation.

It does not establish complete protection against races
or substitution during initial resource acquisition.

The trusted host must approve the target according to the
actual operating system path resolution semantics.

The implementation does not independently establish:

- Regular-file-only access.
- Directory confinement.
- Symbolic link restrictions.
- Reparse point restrictions.
- Persistent resource identity.
- Immutable file contents.

Platform-specific acquisition and protection mechanisms
may be introduced when these guarantees are required.

## 9. Authority Enforcement

Protected reading requires a valid held capability.

FileReadAccess verifies that the native stream remains
associated with a file before invoking ReadUpTo.

```mermaid
flowchart TD
    Request["Read destination"]
    Valid{"Held capability valid?"}
    Denied["Failure: permission_denied"]
    Behavior["ReadUpTo"]
    Result["Typed read outcome"]

    Request --> Valid
    Valid -->|No| Denied
    Valid -->|Yes| Behavior
    Behavior --> Result
```

An invalid capability must reject the protected operation
before invoking the underlying read behavior.

The authorization check takes precedence over destination
validation and empty destination handling.

A denied read must not consume input or modify destination
storage through the read operation.

The initial implementation does not independently enforce
concurrent access to a capability.

The caller must preserve the applicable ownership,
borrowing and synchronization requirements.

## 10. Lifetime and Transfer

### 10.1. Default State

A default-constructed FileReadAccess does not hold a native
file association.

It represents absent authority.

Reading and explicit closure are denied in this state.

### 10.2. Granted State

Successful issuance establishes held authority.

IsValid reports whether the capability has an associated
native file.

It does not guarantee that subsequent input will succeed.

End-of-stream and other input states remain distinct
from the presence of held authority.

### 10.3. Transfer

The capability is exclusively owned and noncopyable.

Successful move construction and move assignment transfer
the native file association to the destination.

The moved-from capability no longer holds the transferred
file association.

Transfer preserves the applicable native stream position.

Transfer is not equivalent to issuing additional authority.

### 10.4. Release

Explicit closure releases the native file association
according to the underlying stream contract.

Successful closure leaves the capability invalid.

Destruction uses native RAII resource management.

```mermaid
flowchart TD
    Default["Default capability: invalid"]
    Grant["Trusted issuance"]
    Active["Granted capability: valid"]
    Read["Read or EOF"]
    Transfer["Successful move"]
    Source["Moved-from capability: invalid"]
    Destination["Destination capability: valid"]
    Close["Successful close"]
    Released["Closed capability: invalid"]

    Grant --> Active
    Active --> Read
    Read --> Active
    Active --> Transfer
    Transfer --> Source
    Transfer --> Destination
    Destination --> Close
    Active --> Close
    Close --> Released
```

Default, moved-from and successfully closed capabilities
reject protected reads.

Implicit release during destruction or move assignment
does not provide an explicit release result.

Close should be used when the caller must observe the
reported closure outcome.

### 10.5. Revocation Limitations

Releasing a held capability is not equivalent to remote
revocation by its original issuer.

The initial mechanism does not provide:

- Issuer-controlled revocation after transfer.
- Expiration of granted authority.
- Hierarchical delegation.
- Concurrent revocation guarantees.
- Withdrawal of previously disclosed information.

The separate [mediated authority model](delegation-restriction-revocation.md)
supports expiry, delegation and issuer-controlled revocation within
its trusted synchronous boundary. Those controls do not apply
retroactively to an open `FileReadAccess`.

## 11. Result and Error Contracts

### 11.1. Issuance

| Condition | Outcome |
| --- | --- |
| Successful acquisition | Valid FileReadAccess |
| Empty path | std::errc::invalid_argument |
| Embedded null character | std::errc::invalid_argument |
| Acquisition failure reported by the stream | std::errc::io_error |

Embedded null characters are rejected before attempting
native file acquisition.

### 11.2. Reading

| Condition | Outcome |
| --- | --- |
| Invalid held access | std::errc::permission_denied |
| Valid held access | ReadUpTo outcome |
| Authorized empty destination | Successful zero count |
| Authorized EOF without badbit | Successful zero count |

The native read contract established by Task 025 remains
applicable after successful authority verification.

Read failures may occur after partial effects.

An authorization denial is distinct from an authorized
operation that subsequently fails.

### 11.3. Closure

| Condition | Outcome |
| --- | --- |
| Invalid held access | std::errc::permission_denied |
| Successful closure | Successful void result |
| Closure failure reported by the stream | std::errc::io_error |

Previous stream error state is cleared before attempting
explicit closure so that the resulting stream failure
state can report the closure outcome.

The implementation does not preserve every native error
cause.

The public operations and move operations are not declared
noexcept.

Native library exceptions remain possible.

## 12. Native Usage

A trusted host may acquire and use the capability directly
through the public C++ interface.

```cpp
auto access = ue::authority::GrantFileRead(path);

if (!access)
{
    // Handle acquisition failure.
}
else
{
    std::array<char, 256> buffer{};

    const auto read = access->Read(buffer);

    if (read)
    {
        // Consume the first *read elements of buffer.
    }
    else
    {
        // Handle the read failure.
    }

    const auto closed = access->Close();

    if (!closed)
    {
        // Handle the closure failure.
    }
}
```

The example requires the appropriate standard library
headers and a filesystem path approved by the trusted host.

The host is not required to use a dynamic dispatcher or
a global execution context to invoke the public behavior.

## 13. Implementation Characteristics

Task 026 introduces:

- One public specialized authority representation.
- One trusted issuance function.
- One production implementation file.
- One authority test executable.
- No global authority manager.
- No global permission registry.
- No mandatory principal manager.
- No universal policy engine.
- No additional explicit capability allocation.
- No third-party dependency.

The capability directly contains its native input stream.

It reuses the existing result and native behavior
implementations.

The following object sizes were measured during local
validation.

All values are expressed in bytes.

| Representation | MSVC Debug | MSVC Release | GCC Debug | GCC Release | Clang Debug | Clang Release |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `std::ifstream` | 272 | 272 | 520 | 520 | 520 | 520 |
| `FileReadAccess` | 272 | 272 | 520 | 520 | 520 | 520 |
| `TResult<FileReadAccess>` | 280 | 280 | 528 | 528 | 528 | 528 |

All reported alignments are eight bytes.

The capability introduces no additional measured object
storage compared with the contained native stream.

The typed result occupies eight additional bytes in
each tested configuration.

These measurements are not portable layout guarantees.

They exclude external allocations, native resource
consumption, internal buffers and operating system
resources.

Execution latency and allocation frequency have not
been independently benchmarked.

## 14. Validation

The initial authority tests use the deterministic local
file fixture introduced by Task 024.

The test executable consumes only the public engine
interface.

Its runtime checks are organized as follows.

| Test group | Checks |
| --- | ---: |
| Absent authority | 5 |
| Granted access, reading and closure | 11 |
| Authority transfer | 8 |
| Invalid issuance | 3 |
| Total | 27 |

Seven compile-time assertions verify representative
construction, copying and movement properties.

The tests exercise:

- Default denial.
- Explicit authority issuance.
- Authorized reading.
- Empty destination handling.
- Preservation of destination storage during denied reads.
- Authority preservation at end of stream.
- Move construction and move assignment.
- Rejection of moved-from capabilities.
- Preservation of stream position during transfer.
- Explicit closure and subsequent denial.
- Rejection of empty paths and embedded null characters.
- Failure to acquire an unavailable resource.

The complete local validation produced the following
results.

| Environment | Build | CTest |
| --- | --- | --- |
| Windows MSVC Debug | Passed | 6/6 |
| Windows MSVC Release | Passed | 6/6 |
| Linux GCC Debug | Passed | 6/6 |
| Linux GCC Release | Passed | 6/6 |
| Linux Clang Debug | Passed | 6/6 |
| Linux Clang Release | Passed | 6/6 |
| Windows MSVC without tests | Passed | Not applicable |
| Linux GCC without tests | Passed | Not applicable |

All eight builds and 36 CTest executions succeeded.

The authority test executable passed in all six tested
configurations.

The existing error, result, resource and behavior tests
also remained successful.

The local validation does not establish complete
adversarial security or concurrent enforcement.

Automatic operating system handle release and failure
during native stream closure are not independently
instrumented by the initial tests.

## 15. Qualification Status

Task 026 provides additional evidence for:

- Q-01: Direct native invocation using C++ types.
- Q-04: Owned resource and borrowed reference.
- Q-08: Authorization, delegation and revocation.

The initial authorization and exclusive transfer
mechanisms are operational within the trusted native
execution boundary.

Complete Q-01 and Q-04 qualification requires the
applicable milestone-level validation.

Complete Q-08 qualification additionally requires
the applicable delegation and revocation mechanisms.

The following protections remain outside this increment:

- Authentication of external principals.
- General dynamic authorization.
- Issuer-controlled revocation.
- Effective hostile-code isolation.
- Filesystem confinement.
- Concurrent permission enforcement.
- Distributed authority.
- General protection against resource exhaustion.

No unsupported security guarantee is established merely
by the presence of the public interface.

The subsequent Task 038 introduces mediated dynamic protected effects
while preserving this direct native mechanism. See
[Authority Enforcement](authority-enforcement.md) for its scope and limits.
Task 039 extends mediated authority with controlled delegation,
restriction and revocation; see
[Delegation, Restriction and Revocation](delegation-restriction-revocation.md).

## 16. Technical Decisions

| ID | Decision |
| --- | --- |
| AP-23-01 | Establish the approved host and engine as the initial trusted execution boundary. |
| AP-23-02 | Require authority to originate from legitimate issuance or effectively established trust. |
| AP-23-03 | Deny protected effects when applicable authority is absent, invalid or insufficient. |
| AP-23-04 | Restrict authority to the resources and operations required. |
| AP-23-05 | Distinguish identity, authentication, authority, permission, policy and enforcement. |
| AP-23-06 | Permit multiple compatible authorization and policy mechanisms. |
| AP-23-07 | Use a held access capability as the first operational authority mechanism. |
| AP-23-08 | Separate trusted host issuance from authority consumption through explicit contracts. |
| AP-23-09 | Bind the initial access capability to the acquired native resource rather than a reusable path authorization. |
| AP-23-10 | Use an exclusively owned, noncopyable and transferable read-access capability. |
| AP-23-11 | Introduce FileReadAccess and GrantFileRead using existing native mechanisms. |
| AP-23-12 | Verify authority before invoking protected behavior regardless of the supplied read parameters. |
| AP-23-13 | Invalidate successfully transferred or closed access and distinguish this invalidation from issuer-controlled revocation. |
| AP-23-14 | Do not represent logical C++ permissions as effective isolation against hostile native code. |
| AP-23-15 | Introduce no authority manager, registry or policy engine without a demonstrated requirement. |
| AP-23-16 | Validate permitted access, denial, transfer, invalidation and absence of protected read effects during authorization denial. |

## 17. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Fundamental Error Semantics](error-semantics.md)
- [Typed Results and Native Contracts](native-results.md)
- [Native Resource and Lifetime Semantics](native-resources.md)
- [Native Behavior and Invocation](native-behavior.md)
