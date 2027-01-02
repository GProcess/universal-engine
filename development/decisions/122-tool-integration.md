# Task 122 — Tool integration

[Plan](m12-task-plan.md) · [Task 119 review](119-development-toolkit-preflight.md) · [Tasks 120 and 121 closure](https://github.com/GProcess/universal-engine/pull/176#issuecomment-8287538397)

## Approved direction

The maintainer approved TI-122-01 A and TI-122-02 A on 2027-01-01.

- **TI-122-01 A.** Select each tool by an explicit validated descriptor
  containing identity, executable location, version, provenance and
  permissions. No implicit search, installation or shell. A central
  catalog and tool-specific adapters were considered. Neither is needed
  to select a tool in the initial generic contract.
- **TI-122-02 A.** Keep a dedicated supervisor in optional Development.
  Use Windows Job Objects and qualified Linux process-tree supervision,
  considering delegated cgroup v2 where available. Refuse when required
  guarantees cannot be established. Preserve the existing direct-child
  [ExternalProcess contract](../../docs/external-process.md) and mandatory
  core. No separate supervision service.

On 2027-01-01 the maintainer also approved TI-122-03 A, TI-122-04 A
and TI-122-05 A. All five decisions are approved; the B alternatives
below are retained for traceability. M12-E04 remains open.
The trusted-local profile excludes untrusted builds. Process supervision
alone cannot authorize filesystem or network access.

## Approved execution model

```mermaid
flowchart TD
    A["Explicit tool and request"] --> B{"Validate and authorize"}
    B -->|Denied| C["No launch"]
    B -->|Allowed| D{"Prepare native ownership and recheck"}
    D -->|Unavailable| C
    D -->|Ready| E["Start under supervision"]
    E --> F["Drain both streams and monitor the tree"]
    F --> G["Collect exit and cleanup evidence"]
    G --> H{"Tree empty and streams resolved?"}
    H -->|Yes| I["Final receipt"]
    H -->|No| J["Keep ownership and report uncertainty"]
```

Record any native creation separately from permission to run tool code.
A failure after creation must retain a cleanup obligation and report
whether code may have run. Never infer absence of effects from a timeout.

### TI-122-03 — Admission evidence and authority

**A (approved).** Use an owned, typed C++23 descriptor in
`ue::development` with a qualified ID, absolute native executable path,
opaque version text, expected SHA-256, provenance reference and requested
permissions. The trusted host supplies and authenticates this evidence
out of band. Check actual identity and bytes against the approved record.
Do not start a program to discover whether it may run. A later version
probe would itself need an admitted invocation.

Bind the exact argument vector, explicit environment, working directory,
[Workspace](../../products/development/include/ue/development/Workspace.hpp)
incarnation, effect and limits to one move-only prepared request. Recheck
identity, host trust, current authority and workspace state immediately
before launch. Reject missing policy, stale identities, changed bytes,
untrusted loaders, helpers, project scripts or dependency resolution.
Reusing a digest alone grants no permission. Preserve Development-only
installation and avoid exposing native handles or vendor types.

Use the existing initial process limits of 128 arguments, 128 environment
entries and 16,384 combined text bytes with the same separator accounting.
Apply native limits additionally. Preserve empty arguments, reject embedded
NUL, malformed UTF-8 and duplicate environment names ignoring ASCII case.
Keep the environment explicit. No secret inheritance or implicit PATH.
The host must establish a stable trusted namespace for the entire operation.

**B.** Add a separately authorized version-probe operation at admission.
It can detect a mismatch in self-reported version but runs tool code
earlier and requires its own supervision and effect receipt.

### TI-122-04 — Ownership and completion

**A (approved).** Return a move-only running operation with bounded
wait, stop request and explicit collection. Reuse
[monotonic deadlines](../../include/ue/execution/Temporal.hpp) and
[TResult](../../include/ue/foundation/Result.hpp). Require a finite execution
deadline, positive host-selected process limit and bounded cleanup wait.
Distinguish a wait timeout from the execution deadline. On cancellation,
deadline or supervision failure, stop the owned tree and continue draining
within the cleanup budget. Never retry a launch implicitly.

Retain ownership if collection is incomplete. Report exit code or signal,
stop cause, native errors, possible effects and cleanup status separately.
Require a host-owned recovery lifetime before launch for unresolved cleanup.
Destruction must transfer unfinished work to that owner without detached
workers or silent abandonment. Release completed operations promptly.

Qualify a private [Windows job](https://learn.microsoft.com/en-us/windows/win32/procthread/job-objects)
without breakaway, with verified membership before user code and termination
on last handle close. Evaluate a dedicated, already delegated
[Linux cgroup v2](https://docs.kernel.org/admin-guide/cgroup-v2.html)
with creation directly in the group, enforced limits, subtree termination
and observed emptiness. Check prevention of migration out of the group.
A process group or direct-child exit alone cannot demonstrate tree cleanup.
No elevation or system reconfiguration. Missing prerequisites require
a refusal and an explicit gap in positive platform evidence.

**B.** Provide only a synchronous run operation with cancellation.
The simpler API can block the caller through final cleanup and still
needs an owner if native collection cannot finish within the deadline.

### TI-122-05 — Output and overflow

**A (approved).** Drain stdout and stderr independently, preserving
stream identity and byte order per stream. Close ordinary stdin. Approved
per-stream limits are a caller-selected retained prefix up to 1 MiB and
a separate observed-byte budget up to 16 MiB. Allow zero retention.
Require retention at or below the observed budget. Continue draining
after truncation. Exceeding the observed budget triggers termination and
bounded cleanup. Report truncation, bytes observed and incomplete capture
explicitly. Never treat a shortened machine-readable result as complete.

Treat both streams as untrusted bytes. Restrict access to the authorized
caller. Do not copy raw output, environment or arguments into logs or
receipts. Keep redacted diagnostics separate from the captured bytes.

**B.** Terminate on the first byte above the retention bound. It limits
work earlier but a verbose successful tool can lose its chance to finish.

## Evidence required before M12-E04 closure

- Verify typed ownership, moved-from states, boundary sizes, changed
  executable and workspace identity, policy revocation, exact argument
  delivery, minimal environment and independent no-launch markers.
- Exercise trusted test fixtures for both streams under backpressure,
  nonzero exit, parent exit before descendants, inherited pipe writers,
  cancellation, timeout, failure after creation and recovery. Use explicit
  synchronization and independent checks of process and resource cleanup.
- Test missing native facilities and obtain positive supervision evidence
  separately on Windows and Linux. Record unsupported environments.
- Check independent installed consumption, core-only builds, sanitizer
  and analysis coverage, allocation failures, handle counts and paired
  equivalent native timing and allocation workloads. Preserve the full
  applicable integration and distribution gates.
- Real build and Git operations belong to Tasks 123 and 124. No version change or release is authorized.

## In-flight implementation checkpoint

The first internal increment implements per-stream retained-prefix and
observed-byte accounting in `products/development/src/ToolOutput.hpp`.
Storage is provisioned before launch, and the helper performs no native
I/O, allocation, logging or process creation. Overflow is reported without
wrapping the counter. This primitive is not a public API, not a drain loop,
and not evidence of process-tree supervision.

The standalone `products/tests/ToolOutputTests.cpp` fixture exercises
binary prefix order, independent streams, zero retention, exact and
exceeded budgets, invalid limits and continued accounting after overflow.
Targeted GNU 14.2.0 C++23 Release warnings-as-errors and ASan/UBSan runs
passed for blobs `2fcdca15e44eaef02ecd5a58f9c724ae42cd6075` and
`b0495a3719b4499eaf9f9a9fa963522e64c88383`. This is subset evidence,
not a configured repository build or hosted qualification. Formatter,
MSVC, native backends, integration into the optional product test inventory,
installed consumers and full qualification remain outstanding.

Resume on the same task branch: implement owned admission and fresh
workspace/executable evidence, native supervised creation and recovery,
stream draining and operation collection. Connect the helper and fixture
to the complete candidate and its exact hosted qualification inventory.
Do not publish an intermediate PR solely to qualify this isolated primitive.

### Invocation text precondition

Added the internal `ToolRequestValidation.hpp` and standalone
`ToolRequestValidationTests.cpp`. The precondition bounds exact argument
and environment counts and combined UTF-8 text including path and string
separators. Empty arguments/values are preserved; embedded NUL, malformed
UTF-8, relative paths and ASCII-case-folded duplicate environment names
are rejected. Windows lexical rules match the existing local-drive
profile. No filesystem access, admission proof, native argument conversion,
launch, authority or workspace revalidation is implemented by this helper.

Targeted GNU 14.2.0 C++23 Release (-O2) and ASan/UBSan (-O1) standalone
test executions exited successfully with -Wall -Wextra -Wpedantic
-Wconversion -Wsign-conversion -Werror. Exact tested Git blobs:
`8bbdc0da53c9844442caf07c32ead08b580acdaf` (helper),
`515bedbffdc5416becf1083f2ece8714b676c321` (test),
`45b99d7957809a9298569032e4e72b1a251f26be` (unchanged PortableText).
Only the Linux branch of the fixture ran. No clang-format executable or
full checkout was available (GitHub DNS failed in the local environment).
The Windows branch and configured test inventory remain unqualified.

Next: bind the validated input to a move-only descriptor/request and
verify the executable identity/digest and current workspace evidence with
explicit host policy. Do not equate lexical validation with admission.

### Owned admission and Linux executable evidence

Added an internal owned descriptor and move-only prepared request. The
request binds executable identity, SHA-256, exact size, provenance,
version, permissions, argument/environment values, working directory,
workspace incarnation, effect, deadlines, process and output limits.
Preparation and single-use final admission refuse missing policy,
changed evidence, stale workspace, unstable environment, expired deadline
or revoked authority. Authorization and trust are checked before and
after inspection. The inspector and workspace callback are internal
wiring points; they are not public caller-supplied proofs. No launch
operation exists yet.

The Linux evidence helper opens a regular file with close-on-exec and
no final-symlink following, checks device/inode and exact approved size,
streams the exact approved number of bytes through a supplied hasher,
and compares file and path snapshots before returning observed evidence.
The trusted stable namespace remains indispensable. No general
race-proof filesystem guarantee or hard I/O timeout is claimed.
The helper uses a template to accept the approved streaming provider;
production provider wiring and Windows evidence remain outstanding.
The internal descriptor additionally includes the exact executable size
and reuses the project qualified-ID lexical grammar; these are internal
implementation details, not a new public contract.

Targeted local GNU 14.2.0 C++23 Release (-O2) and ASan/UBSan (-O1),
with -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror,
both standalone fixtures returned zero in both configurations.
The reconstructed dependency blobs (PortableText, ToolRequestValidation,
ToolOutput, Result and Temporal) matched Git. ToolAdmissionTests uses
simulated policy and evidence; LinuxToolEvidenceTests reads real temporary
files and checks a known SHA-256 using the local OpenSSL 3.5.5 fixture
provider, same-size byte modification, inode substitution with identical
bytes, final symlink and FIFO refusal, incorrect size and expired deadline.
OpenSSL 3.5.5 is NOT the approved pinned production provider. No native
launch, workspace root verification, Windows execution, hosted CI,
official formatting, installed consumer or full configured build claimed.

Exact new source/test Git blobs, in order (ToolAdmission.hpp,
LinuxToolEvidence.hpp, ToolAdmissionTests.cpp, LinuxToolEvidenceTests.cpp):

- `fe1de4648eea95d5418e2129f4c382645ec90402`
- `e39b445723da7c72df8437f9a915a8bc36d1dc4e`
- `6a3ac5ca912d6582c13dde574a745939b5d3617a`
- `cd571b7df58b7c5dab3094c41dac53670d1c0f9c`

Continue on this branch: wire fresh verification to Workspace's existing
native root-chain checks, integrate the approved crypto provider without
a mandatory core dependency, implement Windows executable evidence and
native process-tree ownership, cancellation, draining and recovery.
Do not start a tool or claim M12-E04 until those prerequisites are met.

### Native workspace evidence

Added the internal WorkspaceToolAccess bridge. It reuses the established
native root-chain verification for all three admitted roots, refuses moved
or incomplete workspaces and mismatched incarnations, opens the exact
working directory, checks its ancestry by native identity and exact path
spelling, and refuses nested volume changes. The host environment is
rechecked after observation. This is native evidence, not tool execution
authority; trusted stable namespace and the separate live admission gate
remain indispensable. No installed public method was added.

Added the standalone WorkspaceToolAccessTests fixture for positive roots,
nested directories, outside and alias paths, missing paths, moved and
wrong-incarnation owners, revoked environment, and Linux link/root
substitution. The test deliberately denies workspace file-effect requests:
checking directory identity does not authorize an external tool's effects.
The fixture is prepared but not executed or wired into the configured test
inventory. The local Git clone failed due to DNS resolution; no native
compile, formatter, test or hosted qualification is claimed for this
increment. Review and integrate this fixture into the full task candidate.

The supervisor still needs to call this bridge at both admission stages,
wire the approved hash provider, implement Windows executable evidence,
and establish native process-tree ownership, stream draining and recovery.
M12-E04 remains open. No tool has been launched.

### Windows executable evidence

Added an internal Windows evidence helper parallel to Linux. It requires a
fixed local drive and exact absolute path spelling, refuses final reparse
points and non-disk or directory handles, uses the native volume/file ID,
checks approved size, and reads only the approved byte count with a
non-inheritable handle denying ordinary write/delete sharing. It checks
metadata and independently reopens the exact name before returning the
observed digest. Stable trusted ancestry, drive mapping, loader and
namespace remain host prerequisites, and there is no hard native I/O
timeout or proof of arbitrary external filesystem race resistance.

The Windows fixture uses the existing Toolkit CNG SHA-256 API as its
test provider, obtains the expected native file ID separately, and
exercises exact digest, altered same-size bytes, replaced file identity,
directory and alias refusal, wrong size and deadline. This is a prepared
fixture only: no Windows compiler, configured test execution or formatting
is available here. Production provider wiring, standalone Development
installation without Toolkit, workspace gate wiring, native launch and
recovery remain outstanding. M12-E04 remains open.

### Shared native integrity and concrete admission wiring

Factored the already approved CNG/EVP implementation into the private
`products/common/NativeSha256.hpp` provider. Toolkit retains its public
declarations, opaque owner, native error mapping, length bound and existing
test-only failure hooks. Development uses the same provider without
installing or linking the Toolkit SDK. Linux Development now explicitly
requires the same exact OpenSSL 3.5.10 Crypto dependency and exports its
link-only dependency; Windows links CNG. The minimal core does not discover
Crypto when both optional products are disabled. No provider download,
fallback, new algorithm, mandatory Engine dependency or archive membership
change is introduced. This is the chosen private implementation reuse
of the already approved provider and Development-only boundary.

`ToolNativeAdmission` binds the real WorkspaceToolAccess and platform
executable inspector at both gates; the host supplies only trust,
environment and effect authority decisions. No native evidence callback
is supplied by the caller to this adapter. The local callback context
is not retained across preparation or consumption. This adapter does
not create or supervise a process, and successful admission is not a
claim that native creation or cleanup guarantees are available.

No configured build or test is claimed for this increment. The local
Git clone still fails DNS resolution and local OpenSSL 3.5.5 is not the
approved provider. Windows and exact-provider testing, the integration
fixture and complete optional-product test inventory, dependency refusal
and independent installed consumer checks remain open. The change to
shared provider source requires requalification of affected Toolkit
evidence as well as Development. Continue with targeted native admission
and provider tests, then native supervisor and recovery. M12-E04 remains
open.

### Configured admission test inventory

Connected the six new internal Development suites (output, request,
admission, workspace evidence, native admission and platform executable
evidence) to CTest and the hosted optional-products exact inventory for
Debug, Release, Development-only and sanitizer configurations. Windows
evidence now uses the shared private provider without requiring Toolkit.
The cross-platform native admission fixture combines real workspace
ownership, native file identity, independently fixed digest, the approved
provider and live host checks; it does not execute the fixture. The
qualification script checks the exact Linux runtime Crypto provider
for both products and explicitly tests missing Development Crypto
configuration refusal.

This is test wiring, not a qualification receipt. The configured
matrix has not been run, and the previous provider qualification cannot
be applied to changed provider source without review and affected tests.
The remaining supervisor, recovery, installed public API, installed
consumer evidence, paired resource measurements and full integration
gates remain open.

### Windows private job owner

Added the internal WindowsToolJob for the trusted Development profile,
separate from the existing LPAC job and direct-child ExternalProcess.
It creates an unnamed, non-inheritable job with the approved positive
active-process limit and kill-on-last-handle-close; breakaway flags are
not enabled. It queries actual limits, exposes only internal creation
attribute binding (PROC_THREAD_ATTRIBUTE_JOB_LIST), verifies the initial
process handle is a live member of the private job, and distinguishes
termination requests from observed active-process count. It rejects
reuse of a job that has previously owned processes. The caller must
keep the owner stationary while the creation attribute list borrows
its handle, and must create suspended without breakaway and verify
membership before resuming. No late-assignment or weaker fallback.

The Windows-only CTest fixture independently creates a suspended copy
of its own test binary in the private job, checks membership and
termination/empty accounting, and never resumes that process. The
fixture is included in the exact Windows optional-product matrix.
It does not exercise descendants, output pipes, running tool code,
process limit enforcement under attempted child creation, or host
recovery. Those remain required. Native Windows compilation and test
execution have not occurred; the local checkout is unavailable and
there is no Windows toolchain here.

The next increment must establish preallocated recovery ownership,
then integrate atomic supervised creation with final native admission,
explicit arguments/environment and streams. The job owner's destructor
alone is not the approved recovery contract. No production launch is
connected, and M12-E04 remains open.

### Host-reserved recovery storage

Added a private, externally serialized ToolRecoverySlot. The host owns
and reserves a stable state before any native creation. An exclusive,
move-only lease permits operation access; a second reservation or
recovery while borrowed is refused. Releasing an incomplete state is
refused. Abandoning a lease requests the state's idempotent stop and
retains the unfinished state at the same address for explicit recovery.
This ownership handoff performs no allocation. Completed state can be
released without issuing a new stop request.

The host must keep the slot alive until every lease and unresolved
recovery is settled; the debug assertion is only a contract check,
not a shutdown/recovery implementation. The fixture uses simulated
state and counters, not native processes. No claims of native cleanup
follow from its result. Production native state must establish actual
completion and record stop/cleanup errors, and host shutdown must
settle recovery explicitly.

Exact standalone GCC 14.2.0 C++23 test on Linux passed at -O2 with
-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror.
The same test passed at -O1 -g -fsanitize=address,undefined
-fno-sanitize-recover=all -fno-omit-frame-pointer with the same warnings.
Input blobs: ToolRecoverySlot.hpp
`8f833d04043f3ed681f7b4d353a8f604ca360779`,
ToolRecoverySlotTests.cpp
`3fe788a7ef1140375b37a532f3fb58cdf7e4c230`, Result.hpp
`471126fccd1acaa1144d3c4d8881d91edb6aadd2`.
The suite is added to the configured Development qualification inventory;
configured builds, Windows, formatting and native recovery are not
qualified by this evidence.

Next: connect the Windows job, explicit creation inputs and pipes to
preallocated host-owned native state, then perform final admission and
suspended atomic creation. Keep all post-creation failures recoverable.
Linux native tree supervision and all integration gates remain open.

### Windows supervised creation and collection

Connected the Windows job to host-reserved stable recovery storage,
preallocated retained stream buffers, exact CRT arguments and a sorted
explicit Unicode environment (using the existing core conversion helpers),
an explicit inherited standard-handle list, EOF stdin and independent
output pipes. Native admission consumes the original immutable request
after resource preparation. Creation uses the job-list attribute and a
suspended initial thread; membership, limits and deadline are checked
before attempting resume. No late assignment, shell, PATH search or
fallback is used. Precreation failures return an error; after creation
the caller receives the lease and separate launch/stop/observation state,
including a conservative possible-effects flag. If membership cannot
be established, stop also addresses the owned suspended root handle.

Added bounded per-poll capture (one available chunk per stream), root exit
and job active-count observations, deadline and output-budget stop
requests, and explicit incomplete capture on cleanup expiry after the
root and tree are observed gone. Unresolved native ownership remains
in host storage on abandonment. This is a trusted-local, serialized
implementation, not a sandbox or hard guarantee about kernel I/O
latency. The host must prevent unrelated inheritable-handle races,
maintain the trusted namespace, and drive polling and recovery. No
background threads or implicit launch retry.

This is unqualified implementation on the task branch: neither Windows
compilation nor native execution occurred in this environment. A bounded
wait interface, native positive and negative fixtures (including actual
descendants, inherited writers and backpressure), explicit host shutdown
recovery, public ownership/receipt API, Linux cgroup backend and full
qualification remain outstanding. Review the complete lifecycle before
any integration. M12-E04 remains open.

### Windows bounded wait and integrated fixtures

Added an internal finite WaitUntil operation. It returns false for a
wait timeout or expired cleanup budget without treating that outcome as
collection; the caller can continue explicit recovery polling. Execution
deadlines are observed by the host-driven poll loop; a caller that
stops servicing a live operation is not covered by a hard autonomous
deadline guarantee. Host lifetime and service of live operations remain
part of the trusted profile and need end-to-end qualification.

Added the Windows-only configured operation fixture. It admits the test
binary itself using independent file identity and a host-computed digest,
then exercises live denial, exact CRT arguments, explicit environment,
EOF stdin, independent binary streams, backpressure after retained-prefix
truncation, output budget overflow, parent exit while a descendant retains
pipe writers, wait timeout without cancellation and host recovery on
abandonment. The descendant is independently observed through its owned
synchronization handle. Native execution, compiler, sanitizer and timing
results are not yet available. The fixture is included in the exact
Windows optional-products inventory with a bounded CTest timeout. Explicit
cancellation/deadline cases, process-limit and failure injection controls,
native resource measurements, Linux supervision, public operation contract
and installed consumption remain required. No M12-E04 closure claimed.

### Linux cgroup v2 native admission

Added the private LinuxToolCgroup owner for an explicitly pre-provisioned
exclusive leaf. It requires a trusted host attestation for stable identity,
exclusive membership, absence of migration/controller mutation authority
for tools and descendants, and no external entrants. It validates the
actual filesystem type, writable mount, device/inode, domain type, exact
finite pids.max, empty/unfrozen state, zero descendants and an available
cgroup.kill control. Opening does not create, migrate, reconfigure or
delete any cgroup. No kill is permitted before a supervisor records
native creation. Termination and observed populated=0 remain distinct.

See the [kernel cgroup v2 documentation](https://docs.kernel.org/admin-guide/cgroup-v2.html).
pids.max bounds kernel tasks (including threads), not only process leaders.
The selected conservative leaf profile requires the exact host-provisioned
limit. A caller-provided boolean is not evidence that migration is actually
prevented; that host provisioning and positive platform proof remain
indispensable. No production clone/exec path is connected in this increment.

The standalone LinuxToolCgroupTests suite passed GNU 14.2 C++23 -O2,
-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, and
-O1 -g ASan/UBSan with -fno-sanitize-recover=all -fno-omit-frame-pointer.
It tests numeric/key parsing, missing or denied attestation, relative
paths, zero limits, a real non-cgroup filesystem and actual read-only
cgroup v2 refusal with matching identity. Exact tested blobs:
`1d6711f6f96c2eab92e7954d79112ff239d7410e` (helper),
`fa013aa8405515e7c0aceb1d664115b41321f93b` (test),
`471126fccd1acaa1144d3c4d8881d91edb6aadd2` (Result).
No writable delegated leaf is available in the local environment.
No cgroup writes or process creation were performed. The Linux configured
test inventory now includes this suite; full configured and positive
native supervision qualification remain open.

Next: connect atomic clone3 CLONE_INTO_CGROUP and pidfd ownership, native
stdio and exec outcome, prove migration prevention with real host
provisioning, and preserve the common recovery and completion obligations.

### Linux atomic creation and collection

Added private single-use LinuxToolLaunch and LinuxToolOperation.
Provision immutable argv/envp, distinct EOF stdin and nonblocking
parent readers, fixed retained storage, a CLOEXEC setup-status pipe,
a private start gate, and host recovery state before native creation.
After concrete admission, revalidate the dedicated leaf and use clone3
with CLONE_INTO_CGROUP, CLONE_PIDFD and CLONE_CLEAR_SIGHAND. No fork,
late assignment or weaker supervision fallback. The child waits on the
gate; the parent verifies the actual leader, one initial task, exact
limit, populated state and deadline before releasing it. The pre-exec
path uses explicit stdio, close_range CLOEXEC, working directory,
signal state and execve. Child setup errors use a bounded native errno
report rather than raw invocation text. EOF without a report is not
proof of successful exec. Host-exclusive child collection and a stable
trusted environment are required.

LinuxToolState retains the group, pidfd, capture and status state in the
preallocated host recovery owner. It observes root collection separately
from cgroup emptiness, captures both streams with bounded per-poll work,
requests cgroup.kill on stop/deadline/overflow/failure, and retains
unresolved ownership on abandonment and cleanup expiry. Wait timeouts
do not by themselves request stop. Servicing is host-driven; no
autonomous deadline, hard kernel I/O latency bound or positive isolation
guarantee is claimed. The host must actually establish migration and
controller mutation prevention, not merely return an attestation.
The conservative pids.max counts tasks including threads.

Targeted local GNU 14.2 C++23 Release and ASan/UBSan standalone execution
of LinuxToolCgroupTests, LinuxToolLaunchTests and LinuxToolCollectionTests
passed (six executions), with -Wall -Wextra -Wpedantic -Wconversion
-Wsign-conversion -Werror, -O2 or -O1 -g with address/undefined
sanitizers and no recovery. LinuxToolOperation.cpp compiled as an
object in both configurations against reconstructed exact repository
headers; no link against the configured product or native supervisor
execution was performed. Exact new or changed code and fixture blobs:

- LinuxToolCgroup.hpp: `6b46ded17c56a890e8096c963ca2b006b349cc95`
- LinuxToolLaunch.hpp: `17aab9dd6340829a13a62bd4974413074f0311a3`
- LinuxToolOperation.hpp: `bb02f70c01390e5fedfd710f15cf4e40580fb5a7`
- LinuxToolOperation.cpp: `4e3116d0b443c7322bb506d8f415c6394edea1c2`
- LinuxToolLaunchTests.cpp: `68bdfbdd8e5c93cad1da2da033385b94899e2598`
- LinuxToolCollectionTests.cpp: `614815fa52569c2af330951c74303bc44232d7a4`
- unchanged LinuxToolCgroupTests.cpp: `fa013aa8405515e7c0aceb1d664115b41321f93b`

The tests cover resource preparation without launch, exact argv/envp,
CLOEXEC descriptors, binary data, nonblocking pending versus EOF,
malformed or partial setup-status reports, and native cgroup refusals.
Local cgroup v2 is read-only. No positive clone, exec, process-tree
termination, migration-prevention or descendant collection evidence
exists. The Linux configured test inventory includes both new suites.
Next: lifecycle and authority review on both platforms, fail-closed
native integration fixtures, actual delegated Linux qualification,
public typed ownership/collection API, host servicing and shutdown,
paired resource evidence and full integration. M12-E04 remains open.

### Common collection and recovery review

Both native supervisors now share an explicit collection predicate.
For a created operation, root exit, confirmed tree emptiness, both
resolved streams and resolved native status/handle obligations are
all required. Failed or missing tree observation invalidates a prior
empty observation instead of allowing stale evidence to establish
collection. This does not turn a failed observation into a successful
stop, nor prove native cleanup.

Recovery storage previously asserted its lifetime contract only in
Debug builds. Destruction with an occupied or borrowed slot now
requests best-effort abandonment for unfinished state and calls
std::terminate in every configuration. The host must explicitly settle
all recovery and leases before destruction. This is a fatal contract
violation guard, not a shutdown protocol or a guarantee of cleanup
on host crash. In particular Linux has no kill-on-host-close guarantee.

Exact local GCC 14.2 C++23 Release (-O2 -DNDEBUG) and ASan/UBSan
(-O1 -g, no recovery) standalone runs of ToolCompletionTests,
ToolRecoverySlotTests and LinuxToolCollectionTests passed, with
-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror.
The completion test covers all 64 predicate combinations and
invalidation after an observation error. The recovery test adds a
Linux-only isolated child with a terminate handler to verify fatal
lifetime refusal in Release and sanitizer configurations. No tool
launch or cgroup mutation occurs. LinuxToolOperation.cpp compiled as
an object in Release against the exact reconstructed headers.
Tested new/changed blobs:

- ToolCompletion.hpp: `d26a932a57cd047763ca013472a308284e8aa6d4`
- ToolCompletionTests.cpp: `c2cd1b243fd7fe7802e1a3ff8dcbccc8f044e7c0`
- ToolRecoverySlot.hpp: `1f26bb3658031edca8116e2a332855d6893b247f`
- ToolRecoverySlotTests.cpp: `84a6805bd066fd999d06fbdc5b1817dae4e6d003`
- LinuxToolOperation.hpp: `daf2fd362c1e7c8756ebb0e98752c04b11e33701`
- LinuxToolOperation.cpp: `9033beab9d5891fec7bba3adca221ede37c46df9`

The new common test is included in the configured qualification
inventory. Windows changes are uncompiled here. Positive native
Linux supervision, Windows qualification, explicit host servicing
and shutdown, typed public API, resource evidence and full integration
remain open. M12-E04 remains open.

### Portable collected result

Added the first installed tool-result types in ToolResult.hpp: common
stop cause, owned binary stream prefixes, observed counts, truncation,
incomplete capture, native exit code or signal, error categories,
possible effects and cleanup expiry. A collected result does not imply
successful execution. Linux EOF on the setup-status pipe is not proof
of successful exec. No native handle or vendor type is exposed.

The internal CollectToolResult adapter refuses missing or unfinished
operations, copies both streams and the receipt before releasing native
ownership, and translates allocation/length failures without consuming
the lease. Both platform stop enums use the same result enum. This is
the result contract only: no installed public launch/operation facade
has been connected. A full allocation-failure control and native
collection integration are still required.

ToolCollectionTests passed standalone GCC 14.2 C++23 Release
(-O2 -DNDEBUG) and ASan/UBSan (-O1 -g, no recovery), with all previous
strict warning flags. The simulated operation checks premature refusal,
owned binary prefix, separate truncation/incompleteness, signal, errors,
possible effects, cleanup expiry, and one-time collection. The Linux
operation source also compiled as a Release object with the shared enum.
Exact tested blobs:

- ToolResult.hpp: `9ec6b99c25ae461eef6333e87e17d1f0d32ab13f`
- ToolCollection.hpp: `c8c758b517000451ed0c74d83f78d8a6aff790bd`
- ToolCollectionTests.cpp: `464766baf4608387e3ac9817dad0a57c39be6c5b`
- LinuxToolOperation.hpp: `d90c9eb0731daffde90803f1d9ca00a8a075d171`

Added the header to the explicit Development installation inventory
and the fixture to the configured test inventory. Installed consumers,
Windows, positive native Linux execution and full qualification have
not run. Next: connect the collection adapter to a public move-only
operation and explicit host recovery/servicing contract, with native
and installed consumer tests. M12-E04 remains open.

### Public tool operation and recovery facade

Moved the existing request, descriptor, stream bounds and trusted policy
types to the installed ToolRequest.hpp without changing their validation
rules. Tool.hpp connects PreparedTool (move-only, consumed at start),
ToolOperation (exclusive move-only native lease) and ToolRecovery
(stationary single-slot host owner). All facade allocations precede
native creation; a postcreation error is represented by the operation
rather than losing the cleanup obligation. Snapshot and Poll expose
redacted progress and separate native errors. WaitUntil distinguishes
ready, wait timeout and exhausted cleanup budget. Collect uses the
portable result adapter. Abandonment returns unfinished state to the
host; Recover reacquires exclusive ownership for servicing and collection.
The host must keep its recovery owner alive, serialize access, maintain
trust and actively service operations. No autonomous deadline or
host-crash recovery guarantee is claimed.

Linux start requires explicit host provision of the exclusive leaf and
attestation; Windows refuses an irrelevant Linux provision. Attestation
is not positive evidence of migration prevention. No shell, late
assignment or weaker fallback is added. The single-slot owner is an
initial implementation detail of the approved host-owned recovery model;
multiple owners may be used, with distinct host-exclusive resources.

GCC 14.2 C++23 Release (-O2 -DNDEBUG, -Wall -Wextra -Wpedantic
-Wconversion -Wsign-conversion -Werror) compiled Tool.cpp,
LinuxToolOperation.cpp and ToolApiTests.cpp as objects against the
reconstructed repository headers. Nine affected standalone suites
passed in the same configuration: ToolOutput, ToolRequestValidation,
ToolAdmission, ToolCompletion, ToolRecoverySlot, ToolCollection,
LinuxToolCgroup, LinuxToolLaunch and LinuxToolCollection. The public
fixture checks real preparation and precreation refusal through only
installed headers; it is added to the configured build and relocated
Development-only SDK consumer. It has not been linked or executed
locally: the complete checkout and exact dependencies are unavailable.
Exact new and changed source/fixture blobs:

- ToolRequest.hpp: `67a73c38cb50708a62590e32afd1971aee488914`
- Tool.hpp: `e692ed1be2045d8ff76122d8eef23a55b97457c2`
- Tool.cpp: `63c7cb7ac70c35f4de84d882e83c5c82074ff88a`
- ToolAdmission.hpp: `e9c34799e4c5b73fd1b6f20625fd1ea4e47146f2`
- ToolRequestValidation.hpp: `67735724b5b39894a24981d3e2fb171f425d7d7b`
- ToolOutput.hpp: `7d4b4b2ab2b4c4aa6eee54833421b5a391cdae5a`
- ToolNativeAdmission.hpp: `058f89afb64a5abd4a3c98b6be651b4599403202`
- ToolApiTests.cpp: `31b70cd4d346f002f189f690f0984a98d8d1c208`

No Windows compilation, positive Linux supervision, installed consumer
execution or full integration evidence is asserted. Public positive
operation/recovery, allocation-failure coverage, deadline/cancellation,
host shutdown and resource measurements remain required. M12-E04
remains open.

### Public contract reference and collection allocation failures

Added the [tool integration reference](../../docs/tool-integration.md)
and updated the continuity checkpoint to describe the actual branch.
The reference distinguishes the candidate from a published or qualified
release and documents the host's servicing, lifetime and platform
prerequisites, the separate wait outcomes and untrusted result bytes.

The existing collection fixture now optionally uses the established
AllocationTracking failure injector. The two actual allocations for
nonempty retained prefixes are individually failed. Each failure maps
to not_enough_memory, balances temporary allocation/deallocation and
preserves the original lease and both stream counts; the subsequent
collection succeeds. The test uses simulated completed native state,
not live process cleanup. The failure-injection executable is included
in the existing Release allocation qualification lane rather than
overriding allocation in the sanitizer matrix.

Exact local GNU 14.2 C++23 Release (-O2 -DNDEBUG, strict warnings as
errors) normal and failure-injection runs both passed. The tracker
blobs matched the unchanged repository:
`d87b333f48f51f198678ed82d93f793ede8cb35f` (header),
`829286d752b055b92a787d3136bde77c954a8c79` (source).
The changed fixture blob is
`5b01f89ea6f96cf154a01bfa7a80e0083a8cef59`.
No configured build, native operation allocation coverage or installed
consumer execution is claimed. M12-E04 remains open.

### Native public lifecycle and resource qualification fixtures

Extended the Windows operation fixture to exercise the installed public
facade with an owned live operation: move-only lease, immediate wait
timeout distinct from cancellation, premature collection refusal,
explicit repeated stop, execution deadline, a one-process job limit
against a child creation attempt, abandonment, recovery and one-time
collection. The tests use trusted self-fixture modes only. The existing
independent descendant synchronization handle test remains in place.

Added paired Windows native timing and C++ allocation measurements
over eight equivalent public prepare/start/wait/collect operations with
the same argument and binary-output verification. The timing binary is
not allocation-instrumented; the separate allocation binary uses the
existing tracker. Both warm up once and independently compare native
host handle counts before and after the repeated workload. Counts are
host-process handles and C++ allocations only, not a complete native
memory or child resource profile. The native timing includes real
process startup, hashing and cleanup, not just an isolated CPU loop.
The paired fixture binaries run in the hosted Release optional-product
qualification. Their execution, measurements and all Windows compiler
results are still outstanding; no new local native evidence is claimed.

Linux positive native supervision and migration-prevention qualification
remain blocked by lack of a qualified delegated leaf. No weaker
fallback or elevation is authorized. Linux native paired measurements,
failure-after-creation controls, complete host shutdown/servicing
evidence and full integration remain open. M12-E04 remains open.

### Candidate qualification preparation

Both Windows measurement parents now launch the identical uninstrumented
fixture binary, so executable size, digest and actual child workload are
identical. The installed consumer matrix stages each optional SDK with
only the core SDK in a distinct relocated prefix and explicitly rejects
the other optional SDK header tree. This tests actual independent
installation rather than only independent package selection in a
combined prefix. Both adjustments require hosted execution.

The candidate is ready for initial integrated diagnostics through a draft
PR, not for integration. Positive Linux supervision and migration
prevention, native failure/cleanup evidence and full qualification
remain mandatory and outstanding. No release, merge, or M12-E04
closure is authorized by opening the qualification PR.

### First integrated qualification correction

Draft PR 178 at `98ab2bb40a40a322f266b140e97985fe4a1dd9ab`, test merge
`1cda1de27c175efe2a0e78bf89a08822b1279887`, failed the common
impact-policy job in all six workflows. The
[Optional products impact log](https://github.com/GProcess/universal-engine/actions/runs/53197284031/job/164736097382)
shows 47 impact and 40 reuse-policy tests passed, then
CurrentTreeTests.test_exact_package_manifest rejected the installed
tool integration guide's relative link to the non-distributed decision
record. The remaining native jobs did not qualify this candidate.

Changed only that documentation link to the exact public candidate
revision; development records remain outside installed product
documentation. No audit exception, impact-policy change or packaging
expansion. Requalify the corrected candidate before drawing conclusions
about native compilation, execution or distributions. M12-E04 remains
open.

### Reference formatting correction

All six common impact jobs passed for candidate `5116905d071e25fc300a169e05efe3d24faaf303`.
The [reference formatter job](https://github.com/GProcess/universal-engine/actions/runs/53198808197/job/164741035368)
then failed and emitted the exact clang-format 19.1.7 patch. Applied all
35 file patches (94 hunks), requiring the original Git blob prefixes,
every original hunk context, both hunk line counts and the formatter's
resulting blob prefixes to match. No formatting policy or native test
expectation was changed. The new candidate must still pass the actual
formatter and full qualification; native jobs on the previous candidate
were not yet complete when the patch was collected.

### MSVC signedness correction

The [MSVC optional-products build](https://github.com/GProcess/universal-engine/actions/runs/53198808239/job/164741047206)
for candidate `5116905d071e25fc300a169e05efe3d24faaf303` reached the
WindowsToolOperationTests.cpp compilation and failed on C4389,
promoted to C2220 by /WX, when comparing std::optional<uint32_t>
with an int literal. Changed all five exit-code comparisons in
that fixture to unsigned literals, preserving expected values
and warnings-as-errors. The new candidate requires hosted
recompilation and execution; no successful native result is claimed.

### Native static-analysis inventory correction

For candidate `e45911b75b45b7de8d0f56d191f11d8cf2e9ef84`, the
[Clang analysis shard 0](https://github.com/GProcess/universal-engine/actions/runs/53199269973/job/164742509410)
successfully provisioned authenticated OpenSSL 3.5.10 and configured
the optional products, then refused the unconfigured source inventory:
the three previously recognized Windows-only sources plus four new
Windows-only Development translation units. The strict equality check
is correct. Extend its exact platform inventory by precisely those four
files, and expand the actual MSVC /analyze build targets to include
every new Windows and common tool test, including the independent
allocation-failure and native allocation measurement roles.
WindowsToolOperation.cpp is compiled by ue_development through these
targets. No source is exempted from both analyzers. The receipt test
now checks one fewer and one more excluded source relative to the
current exact inventory rather than historical fixed counts.

This is a platform routing correction, not a diagnostic suppression
or a native analysis receipt. The corrected candidate must pass all
four Clang shards, the MSVC analysis build and the exact receipt
checks. Hosted verification remains outstanding. M12-E04 remains open.

### Windows sanitizer fixture runtime provisioning

Historical candidate `e45911b75b45b7de8d0f56d191f11d8cf2e9ef84`:
[MSVC optional products job](https://github.com/GProcess/universal-engine/actions/runs/53199269914/job/164743210644)
completed Debug and Release (16/16 each), separate Toolkit (2/2)
and Development (14/14) Release configurations, and independently
relocated installed consumers (8/8). The native Windows timing fixture
reported eight operations at 31156/31577.7/44817 microseconds
(min/median/max), with host handles 103 to 103. The paired allocation
fixture reported 5272 allocations, 653904 requested bytes and 5272
deallocations, with host handles 109 to 109. These are hosted
observations, not controlled local timing or universal leak guarantees.
ASan compiled the products and fixtures; 15/16 tests passed but
WindowsToolOperationTests failed multiple child-execution cases after
wait timeouts. No sanitizer memory error or conclusive loader error was
reported in that log.

A likely fixture prerequisite is the MSVC dynamic ASan runtime.
The child intentionally receives no ambient PATH; Microsoft documents
that the runtime DLL normally resides beside the compiler and is
found through the developer environment PATH:
https://learn.microsoft.com/en-us/cpp/sanitizers/asan-known-issues
and https://learn.microsoft.com/en-us/cpp/sanitizers/asan-runtime .
The hosted Windows sanitizer build now checks the actual fixture import
table for the x64 dynamic ASan runtime and stages that exact selected
compiler's DLL beside the instrumented executable, requiring matching
SHA-256 bytes. This is limited to the disposable test build; no product
installation, implicit environment inheritance, sanitizer exclusion,
test expectation or native launch policy change. The loader hypothesis
is not a proven root cause until the unchanged instrumented fixture
passes. Requalify all applicable gates, including ASan. M12-E04 remains
open.

### Native fixture and exact analyzer diagnostic corrections

Candidate `89cdf507bd9348af1b843bc82a948c8bd4723676` staged the imported x64 ASan runtime
successfully (SHA-256
`32063918c019be4da8708b77d9af4f8f898e2ab60fe5e10b477ce262e2daf208`).
The [MSVC optional-products log](https://github.com/GProcess/universal-engine/actions/runs/53200515830/job/164747290545)
shows Debug/Release and relocated consumers passed again. ASan no longer
reported the earlier argument/environment, backpressure, output-budget
and live-descendant failures; one independent descendant-exit assertion
remained. Replace its instantaneous post-collection process-handle
observation with a bounded independent wait. Still require successful
collection, confirmed job emptiness, abandonment cause and a signaled
descendant handle. Distinct scheduler observations need not coincide.
Failure diagnostics are redacted; the cause is a hypothesis pending
requalification, not a proven production defect.

The [MSVC native analysis job](https://github.com/GProcess/universal-engine/actions/runs/53200515723/job/164750542168)
reported C6335 on the suspended-job fixture primary thread handle.
Close it explicitly immediately after creation, retain the independent
cleanup owner for failure paths, and fail if the explicit close fails.
No analyzer warning is disabled or newly waived for MSVC.

Downloaded the [Clang shard 1 artifact](https://github.com/GProcess/universal-engine/actions/runs/53200515723/artifacts/18426745138)
and independently matched outer SHA-256
`7b2139c718ef85fb75712334fd7d7516513f709d348a7031514bdc52e6483247`.
Its diagnostic-review.json contains precisely one unexpected finding:
cplusplus.Move at ToolApiTests.cpp:189:34. The approved moved-from
negative control deliberately checks HasValue after consuming the
preparation; defaulted unique_ptr move empties State_ and HasValue
short-circuits before dereference. Preserve the test and record one
exact bounded source/blob/compiler/location disposition under the
existing review policy. No checker is disabled. Hosted requalification
of all corrections remains required; no M12-E04 closure.

### Linux delegated execution qualification

The [previous receipt](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8294117086)
covers head `7d3cffc2e167f1175ff6a5372884034c182e638b` only. Keep the
PR in draft. The new tests do not change production code or the SDK.

The Linux optional-product CTest `ue.development.linux_tool_controls`
uses the public API with a real workspace and the built fixture. It
requires refusal of an ordinary directory and a stale identity without
occupying recovery. The hosted Release allocation executable also runs
these controls. Neither command supplies positive execution evidence.

**Separate mandatory native run.** Use a trusted, non-root Linux host with
a prequalified exclusive cgroup v2 domain leaf under the canonical unified
mount, visible with the same path in procfs. Require an empty, unfrozen
leaf, no subgroups, pids.max of 2, the approved native launch facilities,
and a supervisor authorized to create there and terminate its tree.
The host must independently enforce and document no external entrants,
no tool migration or controller mutation, including descendants, alternate
paths and inherited authority. Ordinary writable delegation alone is
insufficient. Do not grant privileges, change the host or infer policy
from the callback. Keep the trusted build directory and loader stable.

Build `ue_linux_tool_operation_tests` and `ue_linux_tool_measure_allocation`
together in the same Development Release build with testing enabled,
IPO off and the approved dependencies. Both depend on the same standalone
`ue_linux_tool_child`. Supply the canonical leaf path and decimal device
and inode from the trusted provision record. Run in the build directory.

```sh
./ue_linux_tool_operation_tests --qualified-leaf "$leaf" "$device" "$inode" &&
./ue_linux_tool_measure_allocation --qualified-leaf "$leaf" "$device" "$inode"
```

Record the exact revision, build and child hashes, toolchain, host policy
evidence, exit statuses and redacted measurements. Each parent warms up
once, then checks eight identical prepare/start/wait/collect operations,
including binary output and descriptor balance. The timed scope includes
verification. The tracker covers host C++ allocations only. The first
parent also requires a live inherited writer after root exit, independent
pidfd exit observation, stop, deadline, abandonment and serviced recovery,
output overflow and a real postcreation exec refusal. A failed stage or
missing provision cannot count as success.

Root and descendant check their actual membership and require denied
write opens on selected migration and controller files. They never write
those files. These probes are necessary observations for this fixture.
They cannot establish system-wide confinement or replace independent host
policy evidence. No delegated host was available for this increment.
M12-E04, fresh candidate qualification and the independent archive audit
remain open.

### TI-122-06 — Disposable hosted test preparation

On 2027-01-02 the maintainer authorized an exception to TI-122-04 only
for administrative preparation of the disposable Linux test VM in GitHub
Actions. No execution on the maintainer's PC. No administrative product,
test or tool execution, persistent runner changes, release or weaker
production fallback. A separately prequalified external host was considered.
No such host was available to the project during this qualification.

Use the existing same-repository Ubuntu optional-product jobs. The
[preparation script](../../.github/scripts/qualify_linux_tool.sh) stages
the Release executables and exact Crypto runtime as the ordinary runner.
In a clean environment a bootstrap creates a dedicated cgroup v2 domain
with separate host and tool leaves, sets the tool task limit to two and
moves only itself to the host leaf. It assigns an unused numeric group
write access only to the common and destination membership files and
the tool termination file. Directory creation, the host destination,
higher ancestors and controller configuration stay outside that grant.
The bootstrap drops its UID, GID, supplementary groups and capability
sets and sets no-new-privileges before entering the staged directory.
The test VM and its dedicated hierarchy are discarded at job end.

The fixture's hosted mode performs final admission on a fresh joined
thread per operation. Before clone, after the supervisor has opened its
close-on-exec termination descriptor, the host checks positive write
opens, installs an unprivileged Landlock domain denying new file write
opens and requires EACCES on both controls. No file contents are written
by these probes. The child and descendant inherit the restriction and
independently probe actual membership and denied controller access.
The ordinary process limit, status, output and recovery checks still
apply. The parent checks empty membership and unchanged limits outside
each executable. These controls assume the trusted isolated VM, stable
fixture binaries and no competing privileged actor. They do not prove
confinement of arbitrary untrusted builds.

Thread creation and join are outside the paired measurement scopes.
Final policy installation, probes and result verification are inside
both. Allocation tracking remains on the thread doing the work.
The ordinary hosted refusal controls remain separate. A missing facility
or failed control must fail the hosted test. No skip, privileged retry,
new mandatory dependency or change to the installed SDK is authorized.
Record exact hosted results and limitations in PR 178 before closure.

### First hosted execution and terminal failure correction

At `66de409a2938cbca744626957182d2130b82c4f5` (tested merge
`e654268a67faf5e4066ad5d038f9bf3c1cec2058`), both hosted Linux jobs
verified the restricted identity, positive native execution and eight
timed operations with 16 host descriptors before and after.
[GCC](https://github.com/GProcess/universal-engine/actions/runs/53224691348/job/164823465107)
passed requested stop but failed the deadline case before the three
second deadline elapsed. The precise failed observation is unknown.
[Clang](https://github.com/GProcess/universal-engine/actions/runs/53224691348/job/164823465113)
also passed the deadline, abandonment/recovery and overflow cases, then
failed exec refusal. Neither run reached native allocation measurements.

Inspection identified an ordering defect. If the root, tree and both
streams are already resolved when the setup pipe reaches EOF, the final
error report itself makes the operation collectible. Stop previously
returned before recording the failure cause. Preserve that first failure
without writing to an already settled group. Keep the real EACCES check.
This is a demonstrated control-flow defect, not conclusive attribution
of either job failure. Add redacted stage evidence and allow a transient
empty membership read to settle only while the tree remains populated
and the original observation deadline has not expired. Still require
one pinned live descendant, premature collection refusal, exact stop
cause, root code 23 and independent descendant exit. No launch retry.


### Main qualification anomaly — bounded native observation correction

The independently audited PR 178 candidate passed both positive Linux
jobs on kernel 7.0.0-1018-aws and was integrated at
`701f5073c12f82b866fa488a7249f82d65488458`. All six main impact checks selected
full qualification. On kernel 7.0.0-1020-azure, the
[GCC](https://github.com/GProcess/universal-engine/actions/runs/53276762561/job/164989988779)
and [Clang](https://github.com/GProcess/universal-engine/actions/runs/53276762561/job/164989989121)
jobs passed 18/18 Debug and Release tests and the eight-operation timing
workload, with 16/16 descriptors. Both then failed the execution-deadline
tree fixture: live descendant not confirmed (pinned=0) and collection
failure with zero reported observation and stop errors. The logs do not
establish the exact native cause. The Windows job passed. Do not waive
this failure or equate the previous PR evidence with these new runs.

The independent observation fixture previously parsed cgroup.procs as a
single integer and stopped on any nonempty ambiguous snapshot. The
[Linux cgroup v2 documentation](https://www.kernel.org/doc/html/latest/admin-guide/cgroup-v2.html)
specifies a list rather than an ordered atomic single-PID result. The
correction parses complete records, refuses malformed/invalid values,
and treats empty or multiple records as inconclusive within the
unchanged two-second observation deadline. It requires a single positive
PID, a live pidfd and a second matching membership observation before
the existing premature-collection and immediate-wait refusals.
Never accept a repeated or ambiguous identity, retry creation, widen the
deadline or alter process limits. The existing final root exit code,
stop cause, independently signalled descendant, empty leaf and ownership
assertions remain mandatory. Additional redacted progress and collection
fields distinguish early termination, native observation errors and
unresolved cleanup. The corrected test is not a proven attribution of
the main failure. Eight parser controls passed in an extracted GCC 14.2
C++23 strict-warning harness; no native delegated execution or full
fixture qualification is claimed locally (cgroup v2 read-only).
Reference clang-format 19.1.7 is unavailable in this container.
No production source, installed contract, protection or security policy
changes. Full PR and main qualification and archive audits remain
mandatory before closing M12-E04 and starting Tasks 123/124.

### PR 179 — collect the adopted descendant before leaf reuse

On the first corrective merge candidate `f48fed78538b1ea5e49a250e9e1c781cf2df0937`,
[GCC](https://github.com/GProcess/universal-engine/actions/runs/53277916511/job/164993726933)
and [Clang](https://github.com/GProcess/universal-engine/actions/runs/53277916511/job/164993726856)
on 7.0.0-1020-azure passed requested stop. Both then reported launch
error 1, MayHaveRun false, signal 9, no observation or stop error and
an empty leaf in the deadline case. The new child was stopped before
gate release. Parsing membership after root exit cannot correct that
refusal. The specific failed kernel observation is still unproven.

The standalone tree fixture previously left reaping of each orphan to
an external process. Neither a readable pidfd nor an empty cgroup proves
that the orphan has been reaped. Make the test process a
[child subreaper](https://man7.org/linux/man-pages/man2/pr_set_child_subreaper.2const.html)
before the tree cases. After supervisor collection, require the original
bounded pidfd exit observation and a successful nonblocking
[waitid on that pidfd](https://man7.org/linux/man-pages/man2/waitpid.2.html)
with SIGKILL before the independent empty-leaf checks and next launch.
No wildcard wait, new process, retry, limit change, product modification
or relaxation of initial membership checks. This removes an uncontrolled
lifetime from the test. It does not establish that a zombie appeared in
cgroup.procs or that delayed reaping caused the refusal.

A non-root, strict-warning GCC 14.2 C++23 harness exercised the extracted
reaping helper on 32 adopted descendants from joined worker threads.
It accepted 16 SIGKILL exits, rejected 16 normal exits and rejected
second collection in every case, with no remaining children. This is
a targeted lifecycle check only. Both hosted native jobs, the full
matrix and applicable archive audits remain required.

### PR 179 — isolate destructive hosted cases

[Second GCC](https://github.com/GProcess/universal-engine/actions/runs/53278556270/job/164995801876)
and [Clang](https://github.com/GProcess/universal-engine/actions/runs/53278556270/job/164995801937)
runs at `8f4bb2c74c2445afaeb70b610b6d387d7f626a57` on 7.0.0-1020-azure
reproduced the same pre-release refusal even after explicit descendant
reaping. Both passed ordinary Debug and Release, the measurement series
and the requested-stop case. The first launch after cgroup.kill failed.

[Upstream Linux change 8e3599202166](https://github.com/torvalds/linux/commit/8e359920216689b3b79e0fe8961a77fe312a511f)
describes spurious SIGKILL during CLONE_INTO_CGROUP after a destination
has been killed. Empty membership and reaping cannot reset a cgroup's
kill sequence. The pattern is consistent with that issue, without proof
of the exact runner kernel patch set. Do not retry failed operations,
relax initial-process validation, or assume a previously killed leaf is
reusable on every host.

Within TI-122-06 the disposable bootstrap now provisions six separate
destination leaves up front in the same dedicated domain. One clean
leaf serves both paired workloads, including repeated ordinary launches.
Requested stop, deadline, abandonment/recovery, output limit and exec
refusal each use one fresh leaf. Retain the same process, workspace and
recovery owner across the five cases. Reject duplicate identities.
The trusted supervisor has the same two file grants per destination
and the common membership grant. No additional kind of authority, new
privileged phase or product configuration. Each destination retains
pids.max of two. Cases remain sequential. Each tool inherits the same
write denial, including other destinations. Check all six identities,
permissions, limits and empty states before and after each executable.
No launch can be skipped on a passing hosted run.

Keep the single-leaf qualified-host mode for environments that support
reuse after termination. The hosted results do not qualify reuse after
cgroup.kill, arbitrary untrusted tools, or a new production mechanism.
