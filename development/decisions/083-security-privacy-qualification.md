# Task 083 — Security, Privacy and Failure Containment Qualification

Status: integrated and qualified in the representative scope; see §5.
Baseline main `ac767ff92682d553aa4a0f47e0caedd7df07ac71`, tree `c1a9e84c44c1af08b48eab367c16c9ce899a70b2`.
[Task 082 closure](https://github.com/GProcess/universal-engine/pull/80#issuecomment-8033232850),
[boundary inventory](082-architecture-minimality-audit.md#7-security-handoff-boundary-inventory),
[Task 081 ledger](081-operational-coverage-audit.md) and
[approved M08 plan](m08-task-plan.md).

Official version remains v0.6.0 at
`dcd04c23f39d92099d65d033941453fc4ea08e94`.
The baseline differs from the release only in documentation.
The [full exact-release receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031774644)
and [publication receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032390481)
retain their scoped historical evidence. This increment adds tests to
existing CTest/SDK targets, no production implementation, public
contract, dependency, package membership or version change.

## 1. Threat model and acceptance boundaries

Assets: actual acquired resources, held authority and identity
associations, owned/borrowed information and outputs, native code and
its lifetime, bounded execution resources, channel integrity, credentials
and confidential diagnostics. Threats: invalid or stale identities,
authority attenuation failure, malformed/oversized frames, replay,
untrusted producer execution before admission, resource/lease lifetime
invalidation, malicious or interrupted isolated peers, wrong TLS identity,
unexpected side effects or exposure, and exhaustion.

The approved trust boundaries remain unchanged. Trusted in-process
host code, valid native memory, callback contracts, resource stability
and external synchronization are preconditions; not a sandbox against
hostile native pointers or compromised host. Unsupported requested
mandatory protections must refuse. Effective OS confinement requires
the selected native profile and its actual prerequisites. Authentication
is not authorization; no rollback, forced cancellation of already-entered
native effects or durable cross-session deduplication guarantee.
See [operational architecture](../../docs/operational-architecture.md),
[authority enforcement](../../docs/authority-enforcement.md),
[delegation and revocation](../../docs/delegation-restriction-revocation.md),
[isolation admission](../../docs/isolation-admission.md) and
[remote interaction](../../docs/remote-distributed-interaction.md).

```mermaid
flowchart TD
    Request["Caller / isolated or remote peer"] --> Validate["Bounded structure and identity"]
    Validate --> Admit["Explicit trust and admission"]
    Admit --> Authority["Current host grant and exact association"]
    Authority --> Effect["Mediated actual effect"]
    Effect --> Outcome["Confirmed result or explicit failure / uncertainty"]
    Validate -->|Invalid| Refuse["Refuse before prohibited effect"]
    Admit -->|Unavailable or denied| Refuse
    Authority -->|Revoked / absent| Refuse
    Effect -->|Interrupted after entry| Outcome
```

| Boundary | Threat and required observable control | Existing applicable evidence and new evidence |
| --- | --- | --- |
| B01 | Wrong native/semantic association, malformed shape, missing validation or escaped borrow; refuse before inappropriate callback/output | NativeRepresentation, SemanticValue, ContractCompatibility; native representation, conversion, contract and invocation tests; trusted lifetime contract retained |
| B02 | Absent/wrong/expired/revoked grant or invalidated target; no read/write or response mutation on denied operation | ProtectedAuthorityTests, ProtectedResourceTests, ProtectedInvocationTests, RestrictiveConsumer; actual two-file read position/response controls in M03; new synchronized ancestor revocation test below |
| B03 | Duplicate, stale or substituted contribution/point identity; no selected operation before valid association | ContributionResolutionTests, PointConsumer, RestrictiveConsumer; explicit admission and live association checks; no global identity authority |
| B04 | Untrusted or changed native image before admission; no execution marker before trust/integrity and platform preparation | NativeLoaderConsumer, ExtensionLoadingConsumer, trust/dependency controls, exact-image preparation and retained-attempt limits; trusted import environment remains a host obligation |
| B05 | Incompatible ABI or invalid activation/publication; refuse before partial publication, dispose under producer/host ownership | NativeAbiConsumer, AbiNegotiationConsumer, NativeActivationConsumer, NativePublicationConsumer; exact version/layout/phase controls; arbitrary invalid native pointer is outside trusted ABI contract |
| B06 | Replacement or unload during use; preserve existing leases, quiescence and retained mapping or refuse | NativeLifetimeConsumer, NativeReplacementConsumer, callback exclusion, tracked/untracked lease and failed transition controls; no arbitrary physical unmapping guarantee |
| B07 | Cancellation, exhaustion and failed completion; bounded queues, no premature success/termination | ConcurrentExecutionTests, FlowControlTests, ExecutionInteraction, DeferredConsumer; actual join, cancellation, completion and progress; no TSan or general race-freedom claim |
| B08 | Recursive effect or selected policy broadens scope, hides denial or exceeds bounds | RecursiveConsumer, RestrictiveConsumer, M07Integrated; actual effect count, revoked ancestor, stale adapter and correlation rejection; new synchronized invalidation |
| B09 | Malformed frame, partial/unknown progress and invalid child/session | BoundaryFrameConsumer, ExternalProcessConsumer, ExternalSessionConsumer, FramedConsumer; new deterministic resource-protocol/description mutation corpus |
| B10 | Requested native confinement absent or subject uses prohibited file/network/process effects | IsolationConsumer, WindowsJobConsumer, LinuxNativeConsumer; actual M06 native LPAC and Landlock controls, positive execution and fail-closed profiles; applicability by OS remains G04 |
| B11 | Wrong channel/resource/request, replay, quota or expired authority; no unintended bytes read/released | ResourceControlConsumer, ReadSession/ReadProtocol; actual resource protection and quota/replay/refusal; new request/reply mutation corpus |
| B12 | Wrong local process/key or remote certificate/contract; replay, unauthorized dispatch, interruption | LocalInstanceConsumer, RemoteInstanceConsumer, RemoteTlsTests; explicit HMAC and pinned TLS, actual effect/refusal marker, local key exposure control and new TLS wire control |
| B13 | Unsolicited communication, leaked data/path/credential, implicit optional dependency activation | Explicit CLI source, independent core import audit, exact CLI output tests; new syscall observation and synthetic diagnostics/explicit read controls below |

Existing native evidence rechecked by actual successful job logs at
the exact released revision (not new execution):
[CI](https://github.com/GProcess/universal-engine/actions/runs/51574002948)
GCC and Clang Release 98/98 each, MSVC 96/96;
[sanitizers](https://github.com/GProcess/universal-engine/actions/runs/51574002891)
each 80/80 inventory, 79/79 executed after installed SDK exclusion;
ASan/UBSan and leak checks on Linux, MSVC ASan. Thirty named security-
relevant CTest entries passed in each of the three sanitizer and
three Release jobs, including native loading/activation/publication/
lifetime/replacement, external process/session, boundary frame,
isolation admission/native profiles, resource control, local/remote
instance, TLS, protected authority/invocation/resource, concurrent
execution, flow control, recursive and restrictive operations.
[Integrated M06](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8006048655)
establishes separate real platform confinement, not just error returns;
[Integrated M05](https://github.com/GProcess/universal-engine/pull/52#issuecomment-7933026842)
establishes scoped trusted-native lifetime and replacement.
No claim of fresh comprehensive security or dependency-vulnerability
assessment from old test status.

## 2. New permanent adversarial controls

| Existing target / source | New condition and oracle |
| --- | --- |
| ue.boundary_frame / [BoundaryFrameConsumer.cpp](../../examples/sdk-consumer/BoundaryFrameConsumer.cpp) | All 256 byte values at every position of valid resource read request, correlated reply, and fixed external contribution description (159,488 cases total). All proper truncations refuse; any accepted mutation re-encodes exactly; request identity/count must remain valid, replies must match the exact expected identity and count bound. Existing golden-frame and UTF-8 controls remain. No claim of exhaustive multi-byte mutation or protocol-state fuzzing. |
| ue.restrictive / [RestrictiveConsumer.cpp](../../examples/sdk-consumer/RestrictiveConsumer.cpp) | Same actual protected effect succeeds in positive control. A separately executing revoker joins before effect-time recheck; ancestor invalidation refuses, response unchanged, write count and target value unchanged, repeated refusal sticky, callback intentionally returns success but invocation must report permission denied. |
| ue.remote_tls / [RemoteTlsTests.cpp](../../tests/RemoteTlsTests.cpp) | Two observable BIO pairs shuttle real TLS 1.3 records; write/read refuse before authentication and no pre-handshake write bytes appear. After mutual authentication an explicit synthetic sentinel is sent, observed transport bytes do not contain the plaintext sentinel, receiver obtains exact bytes. Existing wrong key, trust and certificate pin controls retained. Representative confidentiality oracle, not cryptographic security proof. |

Revocation does not race unsynchronized accesses to a non-atomic
grant node: join establishes happens-before before the grant is
observed. DR-36-08 and DR-36-10 already require external
synchronization and live post-observation checks. No change to
that contract and no claim that an already-entered effect can be
retroactively revoked. Unsynchronized native access or bypass by a
hostile callback is outside approved guarantee.

### Targeted independent execution

Reused original GCC Complete artifact 17764225688, outer SHA-256
`c5627268d0bcf260b78c0df51b47ffb6b1fe31aa87ad6199474a0a595ee79678`,
inner Complete SHA-256
`0ea68e28629ec3c4189bce620bc26aae4fff2a98002ac02e7b5a6434954b2efa`.
Task 082 previously reconstructed its exact header and example Git
trees; baseline native paths unchanged. Independently checked three
baseline test blobs, then compiled exact proposed source (Git blob
identities below) with GCC 14.2.0, x86-64 Linux kernel 6.18.64,
C++23, -O1 -g -Wall -Wextra -Wpedantic -Werror,
-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer. ASAN_OPTIONS=detect_leaks=1:halt_on_error=1,
UBSAN_OPTIONS=halt_on_error=1. Restrictive fixture links original
libue_core.a and pthread; TLS uses local OpenSSL via pkg-config.
Original archive library and OpenSSL are not newly sanitizer-instrumented.
No other native toolchain execution implied.

| Exact pre-format test blob | Observed result |
| --- | --- |
| 483db8075e6c1b86ddfe21130e50554abdb210ab | Protocol mutation controls: 159488 cases; Boundary frame: OK |
| 8d85792bed8f87611b2ffea5db7b09e3a7fecf0e | Synchronized authority invalidation: OK; Extension-provided authority: OK |
| e78313a3bae66566b6b014541b5a8ea976691e5c | Authenticated TLS wire confidentiality control: OK; Remote TLS 1.3 mutual certificate and pin controls: OK |

All three processes returned 0 with no reported sanitizer diagnostic.
These are independent targeted executions, not substitute for the
required full pre-integration native/SDK/distribution gates.
The exact reference clang-format 19.1.7 is unavailable in this
environment; the remote formatting check is required.

## 3. Privacy and Q-28 candidate evidence

Static review: explicit native CLI reads a caller-selected path into
a bounded buffer and emits requested bytes to stdout; error text is
generic. Four compiled core translation units and CLI source contain
no automatic network or logging service. Header inventory and
selected socket call sites show local endpoint pairs, AF_UNIX,
AF_ALG kernel cryptography (not external communication), and
explicit optional remote listener/connect. No mandatory external
telemetry or collection service identified. Native TLS/crypto calls
use established providers. Host-supplied callbacks, OS facilities,
environment configuration, provisioning, diagnostic sinks and third-
party dependencies retain their own trust and protection obligations;
no claim that arbitrary application or dependency code cannot emit
telemetry. G08 handles complete dependency vulnerability/provenance
assessment; a discovered mandatory confidentiality defect remains
blocking, irrespective of task ownership.

### Actual CLI observation

Executed the verified original GCC Runtime executable in the
isolated analysis environment; executable from Complete:
SHA-256 `0a3680d0fd3d0f2a87a6a82680051cecc8cf2686773f7c0c2610fdb2d3a524f8`.
No external host or credentials used. Linux x86-64 ptrace TRACEME,
SIGSTOP, PTRACE_O_TRACESYSGOOD and PTRACE_SYSCALL from exec through
exit, recording orig_rax at each syscall stop. Detect socket-related
numbers 41–55, 288, 299, 307 and clone/fork/vfork/clone3
56, 57, 58, 435. Child stdout/stderr redirected to separate
temporary files, stdin /dev/null, only PATH and C locale environment,
no deliberately inherited communication endpoints. Fail if process
spawning occurs (no unobserved descendants). Synthetic marker file
contains 29 bytes including NUL and non-UTF-8 byte; a synthetic
private-looking path and unknown argument are used for diagnostics.
Compare exact bytes and expected exit status, inspect both outputs.

| Path | Exit | Syscall stops (entry and exit) | Network / spawn syscall sets | Output |
| --- | ---: | ---: | --- | --- |
| no args | 0 | 129 | empty / empty | exact 23-byte version |
| --version | 0 | 129 | empty / empty | exact version |
| --help | 0 | 129 | empty / empty | 112 bytes, no secret |
| explicit read | 0 | 137 | empty / empty | exact 29 bytes, empty stderr |
| missing file | 1 | 129 | empty / empty | empty stdout, generic 43-byte stderr |
| unknown command | 1 | 127 | empty / empty | empty stdout, generic 24-byte stderr |
| extra arguments | 1 | 127 | empty / empty | empty stdout, generic 26-byte stderr |

All seven pass; neither sentinel nor private-looking path/argument
appears in diagnostic output. Positive observer control: separately
compiled native C program explicitly creates AF_INET SOCK_STREAM
socket and binds INADDR_LOOPBACK with port zero; exit 0, observed
syscall numbers 41 and 49 in 65 syscall stops. No external traffic.
The syscall observation is a bounded test on these native code paths,
not a system-wide monitor, general covert-channel proof or Windows
network observation. To reproduce using an equivalent Linux tracer,
follow exec and descendants, enable network and process syscall
observation, separate stdout/stderr, preserve the synthetic expected
output oracles and run the positive control. Repeat actual Windows
default/explicit CLI scenarios through the applicable matrix; direct
Windows network tracing has not been performed. The Task 082 PE
import inspection and exact source evidence support core separation
but do not themselves prove runtime absence of all network effects.

### Local instance confidentiality and authorized interaction

Independently compiled original LocalInstanceConsumer with GCC 14.2.0,
C++23, -O1 -g, warnings as errors, installed header tree and original
core archive, pthread. Crypto/native controls exited 0. For each of
good, wrong-key, no-grant and revoked, launched two independent
processes in a fresh temporary directory; both exited 0. Existing
fixture validates success or exact refusal/indeterminate outcome
and actual effect count. Each leaves only two 80-byte public instance
descriptors; neither test key (32 repeated synthetic bytes) nor its
wrong-key variant occurs in those files or either process stdout/
stderr. No real secret persisted or disclosed. Source shows HMAC
transcript sends nonces/proofs, not raw shared key, and session
does not retain the key. Local IPC relies on native peer/user access
controls; it is not claimed to encrypt arbitrary local payloads or
protect against compromised same-user processes.
Remote fixture provisions key locally, sends public certificate
only; TLS new actual wire test establishes controlled confidentiality
of the explicit payload. No automatic peer discovery, credential
enrollment, key persistence or cloud service.

## 4. Finding and qualification dispositions

| Item | Disposition before remote qualification |
| --- | --- |
| G02-B02 | Synchronized effect-time invalidation and sticky refusal new positive/negative control passed locally. Arbitrary simultaneous revocation is not part of approved contract; no contract alteration. |
| G02-B09/B11 | New deterministic boundary corpus passed locally under ASan/UBSan; existing session and actual resource controls retained. |
| G02-B01/B03–B08/B10/B12 | Reviewed actual implementation boundaries and retained scoped exact historical operational and sanitizer evidence; no demonstrated new mandatory implementation defect in this review. Full candidate native qualification remains required. |
| G03-B12 | Actual local key exposure checks and TLS authenticated wire control passed locally; host key provisioning and local native trust scope explicit. |
| G03-B13 / Q-28 | Default/no-consent and explicitly requested CLI evidence observed on Linux; source and imported runtime support isolation. Direct Windows network observation and all-environment proof not established. Reassess representative scope with actual complete remote matrix and G04, no silent waiver. |

G02 and G03 remain open at this checkpoint, and Task 083 is not
closed. No demonstrated material security choice is required for the
three added test controls; no security policy or protection weakened.
Full four-workflow qualification on exact candidate, all applicable
jobs/steps, independent five outer/eleven inner distribution audits,
actual new test output and post-integration evidence under the active
workflow are required before closure. Do not start Task 084 while the
required Task 083 gate remains outstanding. The final integrated
V1 acceptance remains mandatory.

## 5. Integrated qualification and final disposition

The preceding sections preserve the candidate evidence and its
original limitations. The [complete pre-integration receipt](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8034261844)
and [integration closure](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8034295380)
supersede its pending gate statements. Exact main `7c5d2ad0ff4fda7c5f63c65287a2067ab7e250d5`;
all 27 full PR jobs, five outer/eleven inner audits, four exact-main
INT-01 proofs passed. G02/G03 and representative Q-28 closed;
no unsynchronized revocation, absolute security, direct Windows
network trace or comprehensive dependency guarantee claimed.
[Task 084](084-platform-qualification.md) reconciles the native
platform scope; G05–G10 and integrated 1.0 reassessment remain
mandatory. No public security contract changed.
