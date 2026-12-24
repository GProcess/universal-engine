# Task 084 — Windows and Linux Complete Platform Qualification

Status: platform evidence recorded for integration; final V1 acceptance
remains outstanding. Baseline main `7c5d2ad0ff4fda7c5f63c65287a2067ab7e250d5`,
tree `0ad9481b393560e1419fd33c3f40bf34a37b1dc6`. Official version remains 0.6.0.
[Approved M08 plan](m08-task-plan.md),
[Task 081 ledger](081-operational-coverage-audit.md),
[Task 082 architecture audit](082-architecture-minimality-audit.md),
[Task 083 security qualification](083-security-privacy-qualification.md)
and [Task 083 closure](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8034295380).

## 1. Qualification scope and exact evidence

The [implementation architecture §18](../../docs/implementation-architecture.md#18-platform-qualification)
requires all applicable initial Windows and Linux obligations, not
compilation alone. This task establishes the platform portion (G04,
Q-29) of that acceptance, without declaring final 1.0 complete.
An unsupported mandatory protection must refuse; an unsupported
mandatory capability is not removed from the inventory. Separate
native profiles have explicitly approved, noninterchangeable guarantees.

The exact preceding main is the single-parent protected integration of
PR 81; its tree equals tested merge
`a04e9d0ce3b602b887afa805e619fe76c12a43fc` and corrected head
`3c8b3e270b3bb8b278c7a129e5cd0441bff6d3e2`. Four independent
INT-01 main assessments retained 27 successful full PR jobs and five
audited outer artifacts / eleven inner profiles. The
[pre-integration evidence](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8034261844),
[Linux artifact receipt](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8033980005)
and closure establish exact applicability. No repeat build, test
execution, archive audit or new Windows/Linux native execution
is claimed by Task 084. Review actual environment declarations,
CTest inventory and native control source, and extract previously
unrecorded platform-specific observations from the original logs.
No production, dependency, security, ABI, CI or package membership change.

| Target | Observed runner and toolchain | Full Debug / Release | Without-app | Sanitizers |
| --- | --- | --- | --- | --- |
| Windows x64 | Windows Server 2025 Datacenter 10.0.26100; runner image windows-2025-vs2026 20261213.340.1; MSVC 19.52.37032.0 | 96/96 each | 80/80 | 79/79 executed |
| Linux x64 GCC | Ubuntu 24.04.5 LTS; ubuntu-24.04 image 20261129.29.1; GNU 14.2.0, libstdc++ | 98/98 each | 80/80 | 79/79 executed |
| Linux x64 Clang | Same observed Ubuntu release/image; Clang 19.1.1, libstdc++ | 98/98 each | 80/80 | 79/79 executed |

All three sanitizer inventories 80/80, installed SDK intentionally
excluded from instrumentation, covered by ordinary independent SDK
tests. Linux ASan/UBSan/leak checks; MSVC ASan. No TSan claim.
C++23, warnings as errors; SDK CMake minimum 3.25 and compatible
compiler/runtime/build options. Native C producers use a selected C
toolchain; no mandatory C compiler for plain core consumption.

| Evidence | Windows MSVC | Linux GCC | Linux Clang |
| --- | --- | --- | --- |
| Full Debug | [CI](https://github.com/GProcess/universal-engine/actions/runs/51589831072/job/159454764881) | [CI](https://github.com/GProcess/universal-engine/actions/runs/51589831072/job/159454764932) | [CI](https://github.com/GProcess/universal-engine/actions/runs/51589831072/job/159454764978) |
| Full Release | [CI](https://github.com/GProcess/universal-engine/actions/runs/51589831072/job/159454764938) | [CI](https://github.com/GProcess/universal-engine/actions/runs/51589831072/job/159454764934) | [CI](https://github.com/GProcess/universal-engine/actions/runs/51589831072/job/159454764954) |
| Three optional configurations | [Options](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452470898) | [Options](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452470859) | [Options](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452470959) |
| Paired timing/allocation and failure controls | [Benchmarks](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452470822) | [Benchmarks](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452471082) | [Benchmarks](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452470803) |
| Instrumented native tests | [MSVC](https://github.com/GProcess/universal-engine/actions/runs/51589830930/job/159452452293) | [GCC](https://github.com/GProcess/universal-engine/actions/runs/51589830930/job/159452452211) | [Clang](https://github.com/GProcess/universal-engine/actions/runs/51589830930/job/159452452361) |
| Real distribution/extracted runtime and SDK | [MSVC](https://github.com/GProcess/universal-engine/actions/runs/51589830927/job/159452457607) | [GCC](https://github.com/GProcess/universal-engine/actions/runs/51589830927/job/159452457521) | [Clang](https://github.com/GProcess/universal-engine/actions/runs/51589830927/job/159452457501) |

All jobs succeeded at the exact tested tree. Optional gates check
expected CMake cache flags, library/application presence and exact
CTest inventory via [Qualification.cmake](../../cmake/Qualification.cmake).
Without-tests and library-only deliberately have zero registered tests;
the latter also lacks an application. This is a configuration gate,
not additional runtime test evidence. GCC/MSVC library-only archive
and extracted SDK qualified; Clang library-only build qualified but
no separate archive is required by the approved initial matrix.
GCC/Clang options additionally exercise opposite C-family producers
for the selected replacement test (one test per configuration).
No C++ binary interchangeability follows. G05 covers controlled
resource/performance requirements, G07 covers the detailed ABI envelope,
G08 covers supply chain and reproducibility.

## 2. Every operational obligation by target

The O01–O40 identities are from the Task 081 ledger, which also maps
all ten fundamental responsibilities and Q-01–30. Test suffixes below
are exact registered ue.* names from Qualification.cmake; full
configuration inventories and passing runs establish execution on all
three toolchains. C = common portable/host contract with positive and
negative operational evidence on each target; N = native-dependent
path requiring the additional OS-specific scope in sections 3–4.
Neither designation means portable binaries or arbitrary environment
support. A single portable simulation is never native confinement.
Native integration examples are independently built and run by
[SdkTests.cmake](../../tests/SdkTests.cmake); the actual native
observations are distinguished below from unsupported-platform refusal.

| ID | Obligation | Registered test anchors (ue.*) | Windows MSVC | Linux GCC | Linux Clang | Acceptance scope |
| --- | --- | --- | --- | --- | --- | --- |
| O01 | Native representation — Compatible direct typed interactions | behavior, resource, native_representation | C | C | C | Typed native operation and failure, compatible C++ runtime. |
| O02 | Dynamic representation — Runtime-described information exchange | information, semantic_value, dynamic_foundation | C | C | C | Explicit native dynamic representation; no universal wire representation. |
| O03 | Representation extension — Operational custom representation | representation_extension, semantic_value | C | C | C | Custom representation validation and lifetime. |
| O04 | Conversion — Explicit compatible conversion | native_conversion, conversion_policy, conversion_chain | C | C | C | Explicit compatible conversion and refusal. |
| O05 | Resources — Access, ownership and validity | resource, protected_resource | C | C | C | Native file ownership, borrow and authorized actual reads. |
| O06 | Contracts — Static and dynamic contract semantics | contract_descriptor, contract_signature, argument_validation, contract_conditions, contract_declarations | C | C | C | Static and dynamic declarations, validation and refusal. |
| O07 | Compatibility — Validation, adaptation or refusal | contract_compatibility, conversion_chain | C | C | C | Explicit adaptation; mismatch/undetermined rejection. |
| O08 | Outcomes — Explicit applicable outcome semantics | invocation_outputs, execution_interaction, external_session | C | C | C | Confirmed, refused and indeterminate outcomes. |
| O09 | Static contributions — Operational native contribution | contribution_catalog, contribution_discovery, contribution_extension, dynamic_foundation | C | C | C | Caller-owned registration, discovery and actual invocation. |
| O10 | Dynamic contributions — Operational native dynamic integration | native_abi, native_loader, native_publication | N | N | N | Independent C producer; Windows native loader/CNG, Linux native loader/OpenSSL Crypto, trusted host. |
| O11 | Isolated integration — Effectively confined untrusted implementation | isolation_admission, windows_job_preparation, linux_native_preparation, resource_control | N | N | N | Actual qualified LPAC or sealed static Linux profile; strict/unavailable protection refusal, not universal confinement. |
| O12 | Extension points — Operational custom contribution contract | points | C | C | C | Exact custom extension point and stale refusal. |
| O13 | Recursive extension — Extension-provided additional loading mechanism | extension_loading, native_activation | N | N | N | Selected trusted envelope loader admits further native module. |
| O14 | Dependencies — Resolution and invalid dependency rejection | extension_dependencies | C | C | C | Required dependency order and cycle/identity refusal. |
| O15 | Binding — Explicit and automatic compatible selection | contribution_resolution, contribution_binding | C | C | C | Explicit and automatic scope, ambiguity refusal. |
| O16 | Lifecycle — Controlled activation and deactivation | native_activation, native_publication | N | N | N | Native activation and publication phases, cleanup. |
| O17 | Replacement — Representative safe replacement | native_replacement | N | N | N | Compatible generation cutover, failed replacement preserves contract. |
| O18 | Removal — Preservation of active lifetime guarantees | native_lifetime, native_replacement | N | N | N | Tracked leases/quiescence; unsafe removal refusal. |
| O19 | Authority — Operational extensible authority model | protected_authority, restrictive | C | C | C | Held grant and selected restriction, no authority widening. |
| O20 | Authorization — Effective protected-effect enforcement | protected_invocation, protected_resource | C | C | C | Actual protected effect, no effect on refusal. |
| O21 | Delegation — No implicit authority escalation | protected_authority, effect_bindings | C | C | C | Bounded delegation and attenuation. |
| O22 | Revocation — Enforcement according to defined guarantees | protected_authority, restrictive | C | C | C | Current authority, synchronized ancestor invalidation; no unsynchronized revocation promise. |
| O23 | Trust — Explicit and evaluated boundaries | native_loader, isolation_admission, remote_tls | N | N | N | Explicit trust, integrity and native capability refusal, authenticated TLS separately. |
| O24 | Isolation — Effective confinement or refusal | isolation_admission, windows_job_preparation, linux_native_preparation | N | N | N | Separate real native confinement or refusal; see platform table. |
| O25 | Boundary validation — Controlled rejection of invalid input | boundary_frame, external_session, framed | C | C | C | Bounded data, malformed and correlated refusal; 159488 deterministic mutations. |
| O26 | Resource protection — Effective representative consumption limits | resource_control, windows_job_preparation, linux_native_preparation | N | N | N | Actual mediated byte/request/deadline limits on both OS; native accounting differs. |
| O27 | Privacy — Controlled information exposure | remote_tls, local_instance, remote_instance | N | N | N | Q-28 Linux direct observation, Windows actual output and optional dependency evidence, synthetic key/TLS control; see privacy scope. |
| O28 | Failure handling — Safe refusal and appropriate containment | external_process, external_session, resource_control, remote_instance | N | N | N | Native failure/cleanup and explicit effect uncertainty, no automatic retry. |
| O29 | Native invocation — Direct compatible execution | behavior | C | C | C | Direct typed native path. |
| O30 | Dynamic invocation — Operational resolution and binding | invocation, resolved_invocation, dynamic_foundation | C | C | C | Selected binding and invocation. |
| O31 | Asynchronous execution — Completion and lifetime guarantees | completion, concurrent_execution, deferred | C | C | C | Owned worker, completion and join. |
| O32 | Temporal semantics — Deadlines and waiting limits | cancellation_temporal, execution_context | C | C | C | Monotonic deadlines, no absolute scheduler latency guarantee. |
| O33 | Cancellation — Explicit request and termination semantics | concurrent_execution, cancellation_temporal | C | C | C | Cooperative request and observed termination. |
| O34 | Interaction — Representative calls, messages, events and streams | execution_interaction, messages, events, streams, framed | C | C | C | Calls/messages/events/streams with bounded progress. |
| O35 | Local communication — Operational communication across local boundaries | local_transport, external_session | N | N | N | Native AF_UNIX/socketpair or Windows pipe mechanisms, actual local framing and interruption. |
| O36 | Multi-instance operation — Operational cooperation between instances | local_instance, remote_instance | N | N | N | Explicit same-user local peer identity, optional authenticated TCP/TLS; two processes, loopback only for remote. |
| O37 | Flow control — Explicit bounded-resource behavior | flow_control, streams | C | C | C | Bounded saturation, cancellation, progress. |
| O38 | Composition — Programmable and recursive composition | composition, sequence, control, recursive, restrictive | C | C | C | Selected typed recursive chain and actual protected effect. |
| O39 | Execution extension — Operational additional execution mechanism | deferred, execution_lifecycle, concurrent_execution | C | C | C | Explicit selected worker execution and join. |
| O40 | Effect handling — Correct failure and uncertainty semantics | protected_invocation, protected_resource, restrictive, recursive, remote_instance | N | N | N | Actual denial, failure after effect and indeterminate interruption; no rollback claim. |

All 40 obligations are mapped (26 C and 14 N); no mandatory
obligation excluded. The initial platform-level evidence is scoped
to representative implemented mechanisms and documented operating
preconditions. Final integrated Q-01–30 acceptance (including Q-28
and Q-29), any additional mandatory scenarios and the stable
contract, resource and supply-chain criteria remain required at
089/090. A newly demonstrated mandatory defect reopens its ledger item.

## 3. Native guarantees and fail-closed boundaries

```mermaid
flowchart TD
    A["Explicit requested guarantee and native profile"] --> B{"Exact environment prerequisites available?"}
    B -->|No| R["Refuse before subject execution"]
    B -->|Yes| P["Pin / prepare / verify native state"]
    P --> C{"Current authority and exact verification?"}
    C -->|No| R
    C -->|Yes| E["Execute admitted subject once"]
    E --> F["Observe exit / limits / mediated outcome"]
    F --> G["Confirmed receipt or explicit failure / uncertainty"]
```

| Native requirement | Windows LPAC | Linux native x86-64 |
| --- | --- | --- |
| Exact profile | WindowsLpacProfileV1, caller-provisioned dedicated package and trusted bootstrap, non-elevated restricted token | LinuxNativeProfileV1, bounded static ELF64, nonprivileged stable caller, trusted immutable environment |
| Before execution | Pinned non-reparse image, SHA-256, suspended subject in job, exact token/effective ACL probes, reverify before resume | Sealed executable memfd, AF_ALG SHA-256, pidfd, no-new-privileges, Landlock ABI-3 and Seccomp notification, reverify before single commit |
| Direct resource access | No granted capability SIDs; representative host file denied, ordinary AppContainer control rejected; ACL/OS/broker policy still relevant | Empty Landlock ruleset, default-deny Seccomp; actual positive/negative file-open control and subject denial probes |
| Inheritance and environment | Controlled native environment, no caller sentinel or inherited caller handles; dedicated raw fixture | No caller env or inherited resources; exact descriptors closed on exec; controlled sentinel probe |
| Child/process lifetime | Single active process, child creation blocked, kill-on-close and exact supervisor timeout with positive waiting-image control | Descendant/re-exec/socket probes denied; exact pidfd supervision, timeout and parent-loss termination after actual commit |
| Native memory/CPU | Job aggregate commit bytes and user-mode time, active process limit. Actual native Set/Query verification with subject in job. Not total physical memory or kernel CPU; no independent memory/CPU exhaustion sweep in this fixture | RLIMIT_AS and whole-second RLIMIT_CPU, actual high/low memory and CPU-loop controls, RLIMIT_NOFILE, FSIZE/CORE zero |
| Mediated resources | Separate WindowsReadProfileV1, only exact pipe inheritance; host scope, quota and deadline checks | Separate LinuxReadProfileV1, exact private fd 5; same host scope/quota/deadline checks |
| Unavailable guarantees | Strict portable request, unknown profile, wrong identity, initial/final denial and native errors refuse; no trusted fallback | Strict portable request, wrong platform/image, initial/final denial, missing prerequisites refuse; no weaker fallback |

Source and normative profiles:
[Windows LPAC](../../docs/windows-lpac.md),
[Linux native isolation](../../docs/linux-native-isolation.md),
[resource control](../../docs/resource-control.md),
[isolation admission](../../docs/isolation-admission.md),
[WindowsJob.hpp](../../include/ue/isolation/detail/WindowsJob.hpp),
[WindowsLpac.hpp](../../include/ue/isolation/WindowsLpac.hpp),
[WindowsJobConsumer](../../examples/sdk-consumer/WindowsJobConsumer.cpp),
[LinuxNativeConsumer](../../examples/sdk-consumer/LinuxNativeConsumer.cpp)
and [ResourceControlConsumer](../../examples/sdk-consumer/ResourceControlConsumer.cpp).
The portable strict profile requests all eight guarantees and hard
aggregate limits. Its simulated admission is diagnostic only; neither
native profile is silently promoted to the strict profile. Actual
unsupported requirements must refuse rather than approximate.

Windows actual installed/extracted SDK logs (normal and library-only):
LPAC normal exit 0x2a, supervision expired 0; wait positive control
0x63, expired 0; same waiting image short deadline exit 0x1,
supervision expired 1. Fixture verifies absence of caller sentinel,
host-file ERROR_ACCESS_DENIED and rejected child creation before
returning 42. Ordinary AppContainer effective-access rejection and
actual native job settings verification are required. The fixture
does not attempt a network socket or independently exhaust the job's
CPU/commit limits; do not infer general network denial or an
all-resource ceiling from absence of capability SIDs. Host policy
and approved ACLs must establish additional required protection or
the operation must be refused. Actual resource mediation tests
observe two successful reads with six reserved bytes, authority and
resource mismatch refusal, byte quota, timeout and cleanup. The
approved native job settings plus actual representative quota,
timeout and process controls cover the specified representative
resource-protection obligation; G05 still qualifies measurement
requirements. No new resource guarantee is introduced.

Both Linux normal extracted SDK logs and GCC library-only log contain:
Native Linux controlled execution, denial, timeout and limits: OK;
Native Landlock positive/negative access control: OK;
Native parent-loss termination after exact image commit: OK;
Native Linux mediated execution and failure containment: OK.
The real fixture tests the static entry, blocked file/socket/descendant/
re-execution, time and memory controls and cleanup. The runner explicitly
provisions a non-piped kernel core pattern (recorded value core) in
disposable qualification VMs. It is not a product requirement to
obtain administrative privileges or alter the user's system; if
required native features, non-piped pattern, exclusive descriptor/reaper
ownership or unprivileged host policy are unavailable, refuse native
execution. No runtime promise for every kernel, distro, container or
WSL environment; a kernel version alone is not feature attestation.

The Windows raw headless fixture does not establish support for all
CRT/desktop/dynamic dependencies; the existing contract documents
earlier CRT-based fixture startup hangs / STATUS_DLL_INIT_FAILED,
without an established DLL cause or weakened ACL. Linux closed
profile requires a supported static ELF image (no dynamic loader).
Neither profile is a general desktop application sandbox. These
are existing supported profile conditions, not new exclusions of
the mandatory isolation obligation. Cross-platform refusal checks
exercise the opposite native preparation on each OS, not native
execution of that opposite backend.

## 4. Local, remote and confidentiality envelope

Local transport uses native socket/pipe mechanisms. The explicit local
instance profile uses Linux abstract AF_UNIX and SO_PEERCRED, AF_ALG
HMAC-SHA-256 and native CSPRNG; Windows overlapped named pipe,
current-user DACL, remote-client refusal, native PID and CNG. Trusted
host supplies the exact peer descriptor and pairwise high-entropy secret.
Local HMAC authenticates, does not encrypt arbitrary local payloads.
Stale identity, wrong key/PID, wrong contract and missing crypto
refuse, as do missing/revoked local grants. No ambient discovery or
coordinator.

Remote is explicit optional ue::remote with OpenSSL >=3.0
SSL/Crypto and Windows ws2_32; Linux logs show OpenSSL 3.0.13.
Native trusted Linux loading separately uses OpenSSL Crypto. A
consumer must provision compatible maintained libraries; no
OpenSSL bundling in the initial archives. No default networking,
implicit trust enrollment or grant transmission. Numeric IPv4/IPv6,
mutual certificate verification and exact pin, bounded deadline
and requests, local effect-time authority, explicit uncertainty
and no automatic retry. See
[local multi-instance](../../docs/local-multi-instance.md),
[remote distributed interaction](../../docs/remote-distributed-interaction.md)
and [architecture minimality](082-architecture-minimality-audit.md).

Every normal extracted SDK distribution log records 16 distinct
local and 22 distinct remote successful independent-process
scenarios (positive/negative controls, including five integrated
remote variants). GCC/MSVC library-only extracted SDK logs also
record the same 38 outcomes. Total 114 normal-profile and 76
library-only scenario occurrences, not 190 distinct scenario types.
Native TLS wire confidentiality and pre-authentication refusal,
synchronized authority invalidation and deterministic protocol
mutations all ran in the three corrected sanitizer jobs.
Real TCP IPv4/IPv6 loopback is not cross-host WAN qualification,
firewall, NAT, certificate provisioning or deployment assurance.
No cross-host latency or cross-OS binary compatibility inferred.
Approved initial representative remote scope does not require
cross-host deployment proof.

Q-28 representative evidence is retained as closed in PR 81:
actual Linux CLI no-network/no-spawn and synthetic secret observations;
Windows actual native CLI exact output/error and extracted runtime
controls, no network/crypto import, unchanged core/CLI source;
actual local and authenticated TLS controls. No direct Windows
network tracing or general host/dependency privacy guarantee is
claimed. Actual sandbox network prohibition outside the admitted
profile still needs separate evidence or refusal. Supply chain
G08 and final integrated reassessment remain open. No proven
mandatory privacy defect is waived.

## 5. Runtime and SDK compatibility

[Distribution compatibility](../../docs/distribution-compatibility.md)
and [SDK integration](../../docs/sdk-integration.md) define the initial
Windows x64 MSVC ZIP and Linux x64 GCC/Clang TAR.GZ Release profiles.
Runtime, SDK and Complete inventories 5/222/293 files, exact shared
content and profile metadata verified in PR 81. 5 outer/11 inner
audits and 286 normalized portable paths retained, not repeated.
SDK supports a compatible consuming toolchain/runtime/build
configuration; normal core import does not require OpenSSL or Threads,
as demonstrated by the five independent CMake import probes in Task 082.
SDK binaries are not interchangeable between compiler families,
Debug/Release, arbitrary standard libraries or incompatible ABI
options. Windows shared CRT requires a compatible redistributable.
Linux loader and native C/C++ runtime compatibility must be established
in the actual target environment.

New complementary static check, not an archive audit or execution:
read the already-audited normal GCC/Clang runtime binaries from
artifacts 17769214310 and 17769982117 (outer SHA-256 checked against
the retained receipt before inspection), using readelf --version-info.
Highest directly requested symbol versions:

| Symbol family | GCC | Clang |
| --- | --- | --- |
| GLIBC | 2.34 | 2.34 |
| GLIBCXX | 3.4.26 | 3.4.26 |
| CXXABI | 1.3.9 | 1.3.9 |
| GCC | 3.0 | 3.0 |

Inspected ELF SHA-256 GCC
`0a3680d0fd3d0f2a87a6a82680051cecc8cf2686773f7c0c2610fdb2d3a524f8`,
Clang
`e373f2dd3bdf40cc5a25b8b5017f69d42033c8a6d3f52e4154e310fb03c5b37b`.
Values are direct version needs of these exact CLI binaries, not a
minimum supported distro/kernel, full transitive library inventory
or requirements for all optional SDK paths. Windows PE imports
previously audited (MSVCP140, VCRUNTIME140/_1, KERNEL32 and CRT api
sets, no direct network/crypto imports); no new PE execution.
MSVC binary differences remain documented, not a reproducibility
claim. Task 088 handles supply chain and provenance.

## 6. G04 / Q-29 disposition

The initial platform qualification portion is established: the
complete applicable existing test/configuration and distribution
matrix, 40 obligations traced on each target, actual independent
native profile and consumer behavior, explicit environment
requirements, negative controls and refused unsupported protections.
The evidence supports Windows and Linux within the demonstrated
x64/toolchain/profile envelope, not every system configuration.
No mandatory platform mechanism missing within the approved
representative scope was demonstrated; no new source change or
repeated local handoff is justified. No expanded Windows desktop,
Linux distro/architecture, arbitrary confinement, ABI or hard
resource guarantee is authorized. All untested environment-specific
claims remain unqualified. If a necessary protection cannot be
established in an actual environment, refuse, not fallback.

G04 and representative Q-29 close after applicable documentation
integration qualification. G05–G10 remain open; final 1.0
qualification must reassess the entire acceptance ledger on the
exact candidates/final revision. Task 085 next — Resource and
Performance Qualification (G05), including controlled reference
measurements and justified requirements. No future release approved.
