# Linux native isolation profile 1.0.0

Task 066 introduces a separate optional profile selected explicitly through
`LinuxNativeProfileV1`. The [strict portable profile](isolation-admission.md)
and [Windows LPAC profile](windows-lpac.md) are unchanged.

The owned request supplies
the exact bounded ELF bytes, SHA-256, environment revision, virtual address
space limit, CPU seconds and supervision milliseconds. The Linux x86-64
preparation checks a static ELF64 executable (no interpreter or dynamic
segment, nonexecutable stack and executable entry in a file-backed segment).
It copies the image into an executable memfd, seals writes, size and
execution mode, checks close-on-exec and mode, and hashes the exact descriptor
using kernel AF_ALG SHA-256. No disk pathname or weak hash fallback is used.
The size is bounded to 128 MiB. Image preparation alone is not an admission
receipt or a guarantee of effective isolation.

The independent SDK test checks request defaults and refusal, SHA-256 of
the known vector abc, malformed ELF rejection, wrong digest, actual
sealing, denied writes, truncation and removal of execute mode, move
ownership and descriptor re-verification. Other platforms refuse the native
operation.

## Trusted bootstrap preparation

The native bootstrap owns an atomically acquired pidfd and a private control
socket. The trusted child runs a bounded x86-64 raw syscall bootstrap with
signals blocked, a parent-death signal, verified unprivileged identity, no
new privileges, exact address-space, CPU, core-file, descriptor and file-size
limits, an empty Landlock ABI-3 filesystem ruleset, and a default-deny
Seccomp filter. It closes all inherited descriptors except the exact sealed
image and private control channel, both close-on-exec. The host must provide
exclusive descriptor and child-reaping ownership, a stable nonprivileged
calling thread and immutable trusted system policy, including a non-piped
core pattern. Missing support refuses the profile.

Every execveat is directed to a Seccomp user-notification listener transferred
to the host. The child closes its copy and reaches a kernel-blocked request;
the parent validates its exact identity and syscall arguments, renews authority,
and reverifies the same sealed image and notification. The host commits only this trusted notification, once, then closes the
listener. Subsequent execveat attempts receive a kernel refusal. The host
never receives or answers arbitrary subject notifications. All paths reap
through the owned pidfd or report cleanup uncertainty. The host remains
sanitizer-instrumented; only the bounded post-clone raw syscall path avoids
inherited sanitizer-runtime calls.

## Controlled commit and supervision

The explicit profile requires a nonprivileged, trusted host and its immutable
environment attestation. The trusted calling thread must remain alive; the
child receives SIGKILL on its loss. No hostile same-identity process, concurrent
descriptor transfer, competing child reaper, or mutable host security policy
is covered by this contract. The backend verifies the same prepared image and
kernel notification immediately before its single continuation attempt.
The image and bootstrap channel close on execution; the listener is not
inherited by the subject. No caller-supplied arguments, environment variables,
or standard descriptors are supplied. The profile does not support a dynamic
loader, script, second executable, descendant, networking or mediation.

The supervision deadline uses the monotonic host clock from the commit
attempt. Timeout triggers exact pidfd termination and a separate bounded
cleanup wait. An ordinary receipt reports observed exit status, signal and
whether the deadline expired; it does not prove that the image reached its
entry point. A failure reports the phase, native check where available,
whether subject execution may have occurred, and separate cleanup uncertainty.
The backend does not retry a possibly committed notification.

The resource claims are exact native RLIMIT_AS virtual address space,
RLIMIT_CPU whole-second hard CPU limit, RLIMIT_NOFILE descriptor limit,
RLIMIT_FSIZE and RLIMIT_CORE zero, rather than a portable hard aggregate
resource ceiling. In particular, piped kernel core collectors invalidate
the zero core-file-limit assumption; the backend refuses such environments.
Only disposable GitHub-hosted Linux qualification VMs are provisioned with
a non-piped pattern. Product execution never requires administrator rights.

Qualification uses independent static fixtures with no runtime: a positive
entry-point code and negative checks for inherited descriptors, environment,
filesystem, sockets, descendants and repeated execution; a timed fixture
with a positive completion and a short deadline; a CPU-loop fixture and
an address-space fixture with a positive high-limit control. Independent
native controls establish Landlock read denial after a positive read-open,
and parent-loss termination after observing the committed image identity
on a controlled CPU-loop child. The host test
remains instrumented in sanitizer configurations. Separate timing and
allocation programs compare an already owned validated request with the
public snapshot boundary while performing the same native execution and
checking the same exit status. Shared-runner timing is not controlled local
performance evidence.

## Installed public declaration reference

This explicit closed native profile requires the exact supported Linux
platform, request and live environment/admission evidence. RunLinuxNative
returns a structured native receipt or a phase-specific failure, including
whether subject code may have run and cleanup evidence. Its version, artifact
and resource limits are not automatically interchangeable with another profile.
Unsupported or unavailable protection refuses rather than launching a less
restricted subject.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### LinuxNative.hpp

Include `ue/isolation/LinuxNative.hpp`; namespace `ue::isolation`.

- `inline constexpr SVersion LinuxNativeProfileV1{1, 0, 0};`

**struct SLinuxNativeRequest**

- `SVersion Version{};`
- `ESubjectTrust Trust = ESubjectTrust::Untrusted;`
- `std::vector<std::byte> Executable;`
- `SubjectIdentity ArtifactSha256{};`
- `std::uint64_t EnvironmentRevision = 0;`
- `std::uint64_t AddressSpaceBytes = 0;`
- `std::uint32_t CpuSeconds = 0;`
- `std::uint32_t SupervisionMilliseconds = 0;`

**Namespace declarations (continued)**

- `enum class ELinuxNativePhase { Request, InitialAuthority, Preparation, Verification, FinalAuthority, FinalVerification, Start, Wait, Cleanup };`

**struct SLinuxNativeFailure**

- `ELinuxNativePhase Phase;`
- `std::error_code Error;`
- `bool SubjectMayHaveRun = false;`
- `std::error_code CleanupError{};`
- `const char* NativeCheck = nullptr;`

**struct SLinuxNativeReceipt**

- `int ExitCode = 0;`
- `int Signal = 0;`
- `bool SupervisionExpired = false;`

**Namespace declarations (continued)**

- `using LinuxNativeAuthorize = bool (*)(const SLinuxNativeRequest&, ELinuxNativePhase, void*) noexcept;`

**struct SLinuxNativePolicy**

- `LinuxNativeAuthorize Authorize = nullptr;`
- `LinuxNativeAuthorize Environment = nullptr;`
- `void* Context = nullptr;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline std::expected<SLinuxNativeReceipt, SLinuxNativeFailure> RunLinuxNative(const SLinuxNativeRequest& request, SLinuxNativePolicy policy) noexcept;`
