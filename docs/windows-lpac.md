# Windows LPAC isolation profile 1.0.0

This optional, independently identified native profile is provided by
`ue/isolation/WindowsLpac.hpp`. The caller explicitly selects
`WindowsLpacProfileV1` in an owned `SWindowsLpacRequest`.
There is no conversion from the [strict portable profile](isolation-admission.md),
no downgrade or fallback to trusted launch, and no new portable-core
library dependency. Non-Windows environments refuse native execution.

## Contract and limitations

The profile runs one local native executable, with no supplied arguments,
no inherited caller handles, and no host mediation channel. The request
contains its absolute canonical drive path, SHA-256, dedicated registered
AppContainer package name, host environment revision and explicit limits.
Images are limited to 128 MiB and paths to 259 UTF-16 code units.
The Windows caller must provision the package and read/execute ACLs for
the application and its approved bootstrap resources; it owns profile
lifetime and cleanup. The runner does not mutate ACLs or create profiles.
Both initial and final environment callbacks must attest the same
host-provisioned dedicated, exclusively used package identity, immutable
application/dependency namespace, trusted OS/bootstrap, ACLs and relevant
system policy. Host-side changes must be serialized for the whole run.
A callback is a trusted host contract, not independent proof of these facts.
This protects against the admitted subject, not a malicious host administrator,
kernel, hostile process with host-equivalent rights, or vulnerable OS broker.

| Native protection | Exact scope |
| --- | --- |
| LPAC token | Primary AppContainer token derived from a verified non-elevated restricted caller token, opt-out of all application packages, exact package SID, no capability SIDs, low or lower integrity, no elevation. Access remains governed by Windows ACLs and OS policy. |
| Process creation | Explicit local application, no command shell, suspended creation, job association at creation, child-process mitigation and a single active process. |
| Image identity | SHA-256 of pinned non-reparse disk file, read sharing only, canonical path and matching native file identity, process image query and SHA-256 re-verification at both native gates. Host must keep namespace and dependencies immutable. |
| Memory | Aggregate Job Object commit-memory limit, not all physical memory or kernel allocations. |
| CPU | Aggregate Job Object user-mode execution time, not total kernel plus user CPU or exact instantaneous enforcement. |
| Supervision | Native finite wait following resume; on expiry terminate and confirm the exact owned process. Scheduling, system suspension and cleanup may extend elapsed time. |
| Lifetime | Unnamed noninheritable job with kill-on-close and no breakaway, private process/thread handles, explicit cleanup error if exit cannot be confirmed. |

The runner creates a restricted primary token derived from the current host
using LUA_TOKEN and DISABLE_MAX_PRIVILEGE. It checks TokenElevation on that
source before CreateProcessAsUserW, and separately checks the actual suspended
subject token. Native refusal at either stage is final; there is no unrestricted
creation retry. The ordinary AppContainer control uses the same restricted
source. See [restricted tokens](https://learn.microsoft.com/windows/win32/api/securitybaseapi/nf-securitybaseapi-createrestrictedtoken).

LPAC verification combines creation-time opt-out with effective access checks
on a duplicated subject token (without impersonating it). The exact package
and ALL RESTRICTED APPLICATION PACKAGES grants must succeed; the ALL
APPLICATION PACKAGES grant must be denied. Each in-memory descriptor also
grants World the normal-token access. A successful native AccessCheck call
and the expected granted mask are required for every probe. An ordinary
AppContainer control must fail specifically at the ordinary-package probe.
This avoids relying on the undocumented direct token-information query and
is a scoped effective-access observation, not a universal OS certification.
See [AccessCheck](https://learn.microsoft.com/windows/win32/api/securitybaseapi/nf-securitybaseapi-accesscheck).

LPAC does not imply a globally read-only filesystem. The dedicated package
may access its own data and resources granted by the OS or administrator.
The native profile does not impose a hard ceiling on all open handles,
writable storage, total memory, total CPU or absolute elapsed time.
It grants no network capability, but does not independently audit all
machine network policy or OS brokers. Any additional required restriction
must be established separately or execution refused. Do not select this
profile if the application requires the strict portable guarantees.

The environment is explicitly constructed from the admitted profile
directory and native Windows directory; no caller PATH, arbitrary
variables or standard handles are inherited. Windows can supply mandatory
AppContainer environment/bootstrap state. The working directory is the
image directory. Dynamic dependency policy is part of the attested trusted
host namespace, not a claim that the backend hashes every loaded DLL.

## Admission and completion

```mermaid
flowchart TD
    R["Explicit Windows LPAC request"] --> A["Initial authority and environment"]
    A --> P["Pin and hash image, resolve package, configure job"]
    P --> C["Create suspended LPAC in job"]
    C --> V["Verify token, job, child policy and image"]
    V --> F["Renew authority and environment"]
    F --> E["Reverify same native preparation"]
    E --> S["Resume once"]
    S --> W["Supervise and collect exact exit"]
    C --> X["Refuse and terminate on failure"]
    V --> X
    F --> X
    E --> X
    W --> X
```

`RunWindowsLpac` snapshots the request, checks both authorization
callbacks, and owns all native resources until completion. It does not
expose a launch permit or process handle. There is no user callback
between final native verification and resuming the same suspended thread.
A successful receipt reports the native exit code and whether supervision
expired. Exit code is not an application success interpretation. Refusals
identify the stage, error, whether subject code may have run and a separate
cleanup error, with a static native-check label when available. Cleanup requests termination and waits for confirmed exit;
failure is explicit, and the final owned job is closed. No retry or trusted
fallback. No assertion of instant native termination.

## Qualification

The independent SDK fixture is built separately from the core. The host
creates a fresh package and a temporary directory, copies two controlled
executables, grants read/execute only to the fixture and directory, and
denies the package access to a representative host file. Tests verify
strict-profile refusal, invalid and unknown native requests, initial
authority/environment refusal, wrong image hash, final refusal before
execution, real native LPAC execution and an exit receipt, no inherited
sentinel environment variable, a denied file read, inability to create
another suspended process, bounded supervisor expiry and cleanup.
The MSVC child fixture intentionally uses a headless Win32 entry point,
without CRT startup or ASan runtime loading. This is an independent,
controlled fixture, not a change to the SDK host's compiler protections.
The SDK host remains instrumented in sanitizer runs. Earlier CRT-based
fixtures encountered startup hangs or STATUS_DLL_INIT_FAILED on the hosted
Windows environment despite successful pre-resume checks. The exact DLL or
resource responsible has not been established. No system ACL, UI grant or
capability is expanded to obtain a test pass. The supported bootstrap scope
must be qualified separately for other applications, especially desktop or
runtime-dependent programs. The tests do not prove all possible ACLs or
defeat every OS vulnerability.

The Windows Release timing and allocation targets compare the public
request-snapshot path with a specialized direct composition using the
identical native checks and fixture on an already-owned immutable request.
Seven alternating samples per path report end-to-end times and separately
tracked host C++ allocations; a positive allocation control is included.
Native OS allocations and whole-machine resource usage are not measured.
No timing threshold is a correctness oracle.

Native documentation: [LPAC creation](https://learn.microsoft.com/windows/win32/secauthz/implementing-an-appcontainer),
[process attributes](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-updateprocthreadattribute),
[Job Object limits](https://learn.microsoft.com/windows/win32/api/winnt/ns-winnt-jobobject_basic_limit_information).

The normal and waiting fixtures report their exact native exit codes and
supervision outcomes before checking expected results. A normal-fixture
read failure other than access denied is encoded as 0x10000 plus the low
16 bits of the Win32 error. Loader or bootstrap exits are not accepted as
successful controlled execution. The waiting image first has a positive control with a longer supervision
window and must return its unique post-Sleep exit code. The same image
must then reach supervisor expiry with a shorter window. A loader hang
alone cannot satisfy both controls; an early exit is not a timeout pass.

## Installed public declaration reference

The distinct Windows LPAC profile requires the exact artifact and requested
identity, restrictions, limits and host evidence before execution.
RunWindowsLpac reports the phase, native error and cleanup or execution facts.
Unsupported or unavailable protection refuses; no fallback to an ordinary
process. The receipt is bounded to the selected profile, not a general security
certification or authority grant.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### WindowsLpac.hpp

Include `ue/isolation/WindowsLpac.hpp`; namespace `ue::isolation`.

- `inline constexpr SVersion WindowsLpacProfileV1{1, 0, 0};`

**struct SWindowsLpacRequest**

- `SVersion Version{};`
- `ESubjectTrust Trust = ESubjectTrust::Untrusted;`
- `std::wstring Executable;`
- `std::wstring PackageName;`
- `SubjectIdentity ArtifactSha256{};`
- `std::uint64_t EnvironmentRevision = 0;`
- `std::uint64_t JobCommitBytes = 0;`
- `std::uint64_t JobUserTimeMilliseconds = 0;`
- `std::uint32_t SupervisionMilliseconds = 0;`

**Namespace declarations (continued)**

- `enum class EWindowsLpacPhase { Request, InitialAuthority, Preparation, Verification, FinalAuthority, FinalVerification, Start, Wait, Cleanup };`

**struct SWindowsLpacFailure**

- `EWindowsLpacPhase Phase;`
- `std::error_code Error;`
- `bool SubjectMayHaveRun = false;`
- `std::error_code CleanupError{};`
- `const char* NativeCheck = nullptr;`

**struct SWindowsLpacReceipt**

- `std::uint32_t ExitCode = 0;`
- `bool SupervisionExpired = false;`

**Namespace declarations (continued)**

- `using WindowsLpacAuthorize = bool (*)(const SWindowsLpacRequest&, EWindowsLpacPhase, void*) noexcept;`

**struct SWindowsLpacPolicy**

- `WindowsLpacAuthorize Authorize = nullptr;`
- `WindowsLpacAuthorize Environment = nullptr;`
- `void* Context = nullptr;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline std::expected<SWindowsLpacReceipt, SWindowsLpacFailure> RunWindowsLpac(SWindowsLpacRequest request, SWindowsLpacPolicy policy) noexcept;`
