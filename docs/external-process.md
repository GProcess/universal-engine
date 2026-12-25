# External Process Foundation

Task 061, M06. Optional C++23 adapter
`ue/process/ExternalProcess.hpp`. The mandatory core, native extension ABI
and existing execution records are unchanged. Initial supported profiles:
Windows with the native Win32 process APIs, and glibc Linux (2.34 or later)
with pidfd open, poll, signalling and waitid support (Linux 5.4 or later,
subject to actual runtime checks). Unsupported profiles refuse native
preparation; no weaker fallback for normal supervision.

## Trust boundary

This adapter launches **trusted direct children only**. Process separation
does not establish confinement, resource restrictions or protection from
malicious code. The host must independently establish trust, executable
identity and stability, complete path ancestry, working directory,
native loader/import and interpreter configuration, null device identity,
process and environment integrity, applicable nonprivileged operation
and stable native process ownership. The explicit synchronous callbacks
are trusted host decisions, not proofs produced by returning true.
No shell is inserted or PATH searched; the selected artifact may itself
invoke other code. No signature checking or universal binary provenance
claim. The native loader may run initialization code before readiness.

Windows: the host must also prevent competing broad handle inheritance
during creation, protect the temporary inheritable null-device handle,
and establish trustworthy DOS drive/path mapping. Linux: the host must
maintain exclusive child collection, not ignore SIGCHLD or set
SA_NOCLDWAIT, and prevent other threads, libraries or handlers from
reaping the child; the child must remain signalable by the owner.
No global signal disposition is modified. No tracing or external
manipulation of child identity is supported. These conditions apply
through the entire lifetime, including failure cleanup.

## Specification and preparation

SProcessSpecification owns an absolute native executable path, absolute
working directory, UTF-8 argument vector (excluding argv[0]), and explicit
environment name/value pairs. Initial Windows paths are local DOS drive
paths, not UNC/device paths or alternate streams. Each path is checked
for a valid UTF-8 representation and appropriate file/directory kind.
The host remains responsible for effective stability between checks
and execution; file-kind validation does not authenticate bytes.

At most 128 arguments and 128 environment entries, with a combined
16,384-byte text budget including one separator byte per string.
Reject embedded NUL, malformed UTF-8 and nonportable environment names.
Names use ASCII letters/underscore followed by letters/digits/underscore,
with case-insensitive duplicate rejection on both platforms. Empty
arguments and values are valid. No inherited variables or implicit
SystemRoot/PATH insertion. Host supplies all required environment values.
Windows additionally enforces the native command-line length bound and
uses Microsoft CRT quoting for distinct Unicode arguments. The consumer
must use compatible parsing; arbitrary custom command-line parsers are
outside this profile.

PreparedProcess::Prepare validates and calls explicit trust, environment
and authorization decisions. It owns the specification and is move-only.
No native process is created. Launch consumes the preparation even on
failure, revalidates the specification and requests fresh admission plus
explicit authorization for abandonment termination. Callbacks are
synchronous and non-reentrant for the same owner; no callback context
is retained. Caller-side allocation to construct a specification is
outside the adapter's error boundary.

## Creation and observation

```mermaid
flowchart TD
    P["Owned prepared specification"] --> A["Fresh trust/environment/authority"]
    A --> N["Native preparation"]
    N --> C["Create exact child"]
    C --> O["Exclusive native owner"]
    O --> W["Observe or wait"]
    O --> T["Authorized termination request"]
    T --> W
    W --> E["Confirmed exit"]
    E --> R["Release native identity"]
    A -->|Refused| F["No target execution"]
    N -->|Failed| F
    C -->|Identity failure after creation| X["Explicit cleanup and uncertainty"]
```

Windows CreateProcessW receives an explicit application and mutable
CRT-quoted command line, an explicit double-NUL-terminated Unicode
environment and working directory. STARTUPINFOEX lists only the
inheritable null-device handle used for the three standard streams.
The primary-thread handle is closed; the process handle establishes
exact identity. No job object, descendant control or privilege
transformation is included.

Linux posix_spawn receives explicit argv and envp, changes to the chosen
directory, opens /dev/null for descriptors 0–2 and closes all descriptors
from 3 upward in the child using glibc file actions. The child signal mask
is empty; inherited ignored dispositions remain applicable, so the host
must establish compatible signal context. The adapter checks SIGCHLD
and pidfd facilities before creation. On success it obtains a pidfd for
the exclusively owned, unreaped child. If this acquisition fails, the
preauthorized failure cleanup first checks/reaps the exact child or
requests termination of the still-unreaped PID and collects it under
the indispensable exclusive-collection precondition. Native code may
have run in this path; the failure carries that fact and a separate
cleanup error. There is no PID-only supervision fallback.

ExternalProcess owns the child and prepared specification; noncopyable,
move-constructible, not move-assignable. Id is diagnostic, zero after
move/release, and not an authority or native handle. All public operations
on the same object require external serialization. No background worker
or global registry. No promise of readiness, business completion,
absence of effects, hard time bound or cancellation of child work.

Observe returns a confirmed native exit receipt or an empty optional if
termination is not confirmed. Wait uses a monotonic absolute optional
deadline and a native wait (Windows process object, Linux pidfd poll
followed by waitid P_PIDFD). Readiness is checked before expiration;
expired wait does not stop the child. Linux EINTR repeats the wait with
the same absolute deadline. Native errors remain error codes, not a
successful timeout. Exit observations are cached until explicit release.
Windows reports the native 32-bit exit code (including 259 if actually
terminated); it does not infer a cause from that code. Linux distinguishes
ordinary exit from signal termination. No application-level interpretation.

RequestTermination requires explicit current authorization. Requests
target the exact native process handle/pidfd only; Windows requests exit
code 1, Linux SIGKILL. This is a request, not exit confirmation. Natural
termination can race a request. On Windows, TerminateProcess can return
ERROR_ACCESS_DENIED for an exiting process. Cleanup allows a bounded
one-second observation interval on that specific error, using the
original owned process handle. Only a confirmed native exit receipt
permits success; otherwise the original termination error is preserved.
This is not an authorization bypass or a general cleanup deadline.
No descendants or process groups are signalled. No automatic retry of
application work. Cleanup uses the
abandonment authorization obtained before launch to request termination
if needed and confirm/collect exit. Release is refused until exit is
confirmed. Destruction attempts the same cleanup without callbacks and
may block. Explicit Cleanup is preferred so errors can be observed and
the owner retained for recovery. A destructor cannot report cleanup
failure; native resources are closed on destruction, and a violated
host contract, native failure, or abrupt host death can leave a child
uncollected or alive. No intentional detach API or unconditional
no-orphan guarantee.

## Qualification

The independent executable fixture does not include or link UE.
The consumer checks denied and consumed preparations, absent execution
markers, absolute paths and bounded UTF-8, structured empty/quoted/
backslash/Unicode arguments, explicit environment, working directory,
standard-stream redirection and an intentionally inheritable sentinel,
native creation failure, move-only ownership, expired waits, authorized
termination and separate confirmation, explicit release, abandoned-child
cleanup and incompatible Linux SIGCHLD refusal. Tests use actual child
exit codes and native observations; timing is not a correctness oracle.
The installed SDK option and run target rebuild both programs.

Separate Release timing and allocation executables compare seven
launch/wait/release paths with direct orchestration of the same low-level
native operations and equivalent admission. Spec construction and initial
preparation are outside the measured interval; the benchmark includes
native process startup and exit, not a microbenchmark of one syscall.
C++ allocation instrumentation excludes OS and native library allocations;
releases include spec storage from setup. Positive control and injected
C++ allocation failures check that no child marker is produced by a failed
prelaunch allocation. No arbitrary timing threshold. Full pre/post
qualification remains required; no claim of general native isolation
or universal memory safety.

Further references: [CreateProcessW](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessw),
[Windows handle inheritance](https://learn.microsoft.com/en-us/windows/win32/procthread/inheritance),
[posix_spawn](https://man7.org/linux/man-pages/man3/posix_spawn.3.html),
[pidfd_open](https://man7.org/linux/man-pages/man2/pidfd_open.2.html).

This launch API is for trusted processes. Task 064 defines
[admission requirements](isolation-admission.md). Passing a simulated
admission check does not confine a child process. Review the separate
[Windows LPAC](windows-lpac.md) and [Linux native](linux-native-isolation.md)
profiles for the protections each can enforce. Refuse execution when
the required guarantees cannot be met.

Task 062 adds explicit trusted child endpoint transfer; see the
[boundary representation and local transport](boundary-representation.md)
contract. The ordinary launch path retains its original inheritance rules.

Task 063 composes this owner with bounded local transport in
[ExternalSession](external-session.md). It does not change the process
launch trust or exclusive-collection prerequisites.

Linux pidfd readability may precede collection of a native exit receipt.
A successful nonblocking waitid with no status is an unconfirmed
observation, not a native I/O error. Deadline-bound waits continue
until collection or expiry; unbounded waits may block in waitid after
readability under the exclusive-collection precondition.

## Installed public declaration reference

PreparedProcess owns a validated specification and is consumed at launch. Trust, environment, authorization and abandonment evidence are independently required; LaunchWithEndpoint consumes the exact endpoint even on refusal and separately authorizes transfer. ExternalProcess owns a trusted direct child, not a sandbox or descendant supervisor. Observe and Wait report actual known exit or absence; termination requires live policy, cleanup and release are explicit. Destruction may block while terminating or collecting an abandoned child. Preserve exclusive native collection and serialize operations.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### ExternalProcess.hpp

Include `ue/process/ExternalProcess.hpp`; namespace `ue::process`.


**struct SProcessEnvironmentEntry**

- `std::string Name;`
- `std::string Value;`

**struct SProcessSpecification**

- `std::filesystem::path Executable;`
- `std::filesystem::path WorkingDirectory;`
- `std::vector<std::string> Arguments;`
- `std::vector<SProcessEnvironmentEntry> Environment;`

**Namespace declarations (continued)**

- `enum class EProcessAdmissionPhase { Preparation, Launch, Abandonment, Termination, EndpointTransfer };`
- `using ProcessAdmission = bool (*)(const SProcessSpecification&, EProcessAdmissionPhase, void*) noexcept;`

**struct SProcessPolicy**

- `ProcessAdmission Trust = nullptr;`
- `ProcessAdmission Environment = nullptr;`
- `ProcessAdmission Authorize = nullptr;`
- `void* Context = nullptr;`

**Namespace declarations (continued)**

- `using EndpointTransferAuthorization = bool (*)(const SProcessSpecification&, const boundary::LocalEndpoint&, void*) noexcept;`

**struct SEndpointTransferPolicy**

- `EndpointTransferAuthorization Authorize = nullptr;`
- `void* Context = nullptr;`

**Namespace declarations (continued)**

- `enum class EProcessExitKind { NativeExitCode, Signal };`

**struct SProcessExit**

- `EProcessExitKind Kind;`
- `std::uint32_t Value;`
- `bool operator==(const SProcessExit&) const = default;`

**Namespace declarations (continued)**

- `enum class EProcessLaunchPhase { Admission, NativePreparation, Creation, Identity };`

**struct SProcessLaunchFailure**

- `EProcessLaunchPhase Phase;`
- `std::error_code Error;`
- `bool NativeCodeMayHaveRun = false;`
- `std::error_code CleanupError{};`

**class PreparedProcess final**

- `PreparedProcess(const PreparedProcess&) = delete;`
- `PreparedProcess& operator=(const PreparedProcess&) = delete;`
- `PreparedProcess(PreparedProcess&&) noexcept = default;`
- `PreparedProcess& operator=(PreparedProcess&&) noexcept = default;`
- `static TResult<PreparedProcess> Prepare(SProcessSpecification spec, SProcessPolicy policy);`
- `[[nodiscard]] bool HasValue() const noexcept;`

**class ExternalProcess final**

- `ExternalProcess(const ExternalProcess&) = delete;`
- `ExternalProcess& operator=(const ExternalProcess&) = delete;`
- `ExternalProcess(ExternalProcess&&) noexcept = default;`
- `ExternalProcess& operator=(ExternalProcess&&) = delete;`
- `static std::expected<ExternalProcess, SProcessLaunchFailure> Launch(PreparedProcess prepared, SProcessPolicy policy);`
- `static std::expected<ExternalProcess, SProcessLaunchFailure> LaunchWithEndpoint(PreparedProcess prepared, SProcessPolicy policy, boundary::LocalEndpoint endpoint, SEndpointTransferPolicy transferPolicy);`
- `[[nodiscard]] std::uint64_t Id() const noexcept;`
- `[[nodiscard]] TResult<std::optional<SProcessExit>> Observe() noexcept;`
- `[[nodiscard]] TResult<std::optional<SProcessExit>> Wait(execution::OptionalDeadline deadline = std::nullopt) noexcept;`
- `[[nodiscard]] TResult<void> RequestTermination(SProcessPolicy policy) noexcept;`
- `[[nodiscard]] TResult<void> Cleanup() noexcept;`
- `[[nodiscard]] TResult<void> Release() noexcept;`
