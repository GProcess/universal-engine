# Task 119 — Development & Toolkit preflight

## 1. Scope and pinned evidence

The [M12 plan](m12-task-plan.md) was approved on 2027-01-01 and its
[planning gate](https://github.com/GProcess/universal-engine/pull/173#issuecomment-8281389981)
closed at main `bb60449f74566b5c792977e4d379b39991af5b5d`, tree
`1e90a1b9fbbf1f70ba6e8f6c87f1768841b8115d`.
The [published v1.3.0 baseline](https://github.com/GProcess/universal-engine/releases/tag/v1.3.0)
is `308f23c914575cd5c7b2c8182dffab4d6b05d4a4`.
The planning and publication documentation increments change no native inputs.
Use the [integrated qualification receipt](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8260824639)
and the [publication inventory](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8262505110).
No product implementation or new release in this task.

The pinned Git tree contains 766 tracked blobs: 98 under include/, 19
under src/, 51 under app/, 88 under tests/, 116 under examples/, 19
under cmake/ and 105 under benchmarks/. These are path counts, not
counts of public APIs, tests or executable targets. No dedicated Toolkit
or Development product target is defined in the current root build.

## 2. Reuse and gap map

| Existing implementation and contract | Reuse in M12 | Limit or gap |
| --- | --- | --- |
| [Result](../../include/ue/foundation/Result.hpp), [core targets](../../cmake/CoreTargets.cmake) | Typed expected results, native error codes and independent core | No new mandatory dependency; application-specific errors and diagnostics need explicit boundaries. |
| [Host configuration](../../app/host/Configuration.hpp), [bounded file reader](../../app/host/ConfigurationFile.cpp), [host JSON pin](../../cmake/HostJson.cmake) | Bounded UTF-8/JSON and native file-handling patterns | Host-private implementation, not a public workspace or filesystem-confinement API; leaf no-follow/reparse checks do not prove stable ancestry or prevent all races. |
| [Mediated authority](../../docs/authority-enforcement.md), [FileReadAccess](../../include/ue/authority/FileReadAccess.hpp) | Separate trust, admission, grants and actual effect authorization; explicit read ownership | No general workspace write, rename or filesystem sandbox contract. A path string or declaration is not authority. |
| [ExternalProcess](../../include/ue/process/ExternalProcess.hpp), [process contract](../../docs/external-process.md) | Owned executable, working directory, arguments/environment, explicit policy and direct-child lifecycle | Trusted direct child only. Ordinary standard streams use the null device; explicit endpoint transfer is for cooperating peers. No ordinary stdout/stderr capture, descendant supervision or containment. |
| [ExternalSession](../../include/ue/process/ExternalSession.hpp), [ByteStream](../../include/ue/execution/ByteStream.hpp) | Versioned cooperating sessions, bounded transport, deadlines and uncertain outcomes | Not a protocol spoken by Git or compilers; the in-memory ByteStream is not an OS pipe. |
| [Isolation admission](../../include/ue/isolation/Admission.hpp), [Linux native profile](../../docs/linux-native-isolation.md), [Windows LPAC](../../docs/windows-lpac.md), [Windows Job owner](../../include/ue/isolation/detail/WindowsJob.hpp) | Explicit guarantees and failure-closed native preparation patterns | Linux static image without arguments, dynamic loader or descendants; Windows LPAC single active process and provisioned ACL/identity assumptions. Neither is a qualified general build sandbox. |
| [Extension discovery](../../docs/extension-discovery.md), [publication](../../include/ue/extension/NativePublication.hpp), [SDK example](../../examples/sdk-consumer/NativePublication.cmake) | Existing metadata, observed digest/trust distinction, C ABI, catalog admission and invocation | No project generator, tool resolver or package authoring application. Native loading requires trust; hashing a file does not authenticate it. |
| [Sequence composition](../../docs/sequence-composition.md), [recursive composition](../../docs/recursive-composition.md), [host bounded plan](../../app/host/BoundedPlan.hpp) | Existing explicit versioned composition and ownership patterns | Development step results and effect semantics must be designed; no generic command graph or unbounded scheduler implied. |
| [Installed SDK](../../docs/sdk-integration.md), [install rules](../../cmake/Install.cmake), [distribution audit](../../.github/scripts/audit_distributions.py) | CMake consumption, relocation, original inventory and checksum controls | CI scripts are development evidence, not shipped public Toolkit APIs. Do not copy their trust assumptions into a product. |

The approved dependency direction is Engine <- Toolkit <- Development
where applicable, with Development also using Engine directly. The
Toolkit remains independently consumable without the Development CLI;
neither component is necessary to build or consume the minimal Engine.
Exact targets, headers and package names remain material decisions.

## 3. Threat and environment review

| Boundary | Required control and planned evidence |
| --- | --- |
| Workspace and manifest | Select local roots explicitly; reject ambiguous, malformed, oversized and out-of-scope paths. Consider traversal, case collisions, device paths, symlinks, junctions/reparse points, hardlinks and concurrent replacement. Do not promise confinement from lexical canonicalization. Test observed external markers unchanged on refusal (120, 128). |
| Tool identity and invocation | Explicit executable and dependency trust, version/provenance, working directory, structured arguments and minimal environment. No ambient PATH, hidden shell, secret inheritance, automatic tool download or network. A version string or digest alone does not establish trust (122). |
| Build scripts and children | CMake, Ninja, Git helpers and compilers can execute other code. Trust the exact project, transitive scripts, toolchain files, dependencies and environment, or refuse. Independently qualify bounded process-tree ownership, cancellation and output collection before actual builds. A trusted tool binary does not imply a trusted project (122–123). |
| Diagnostics and output | Treat text/structured tool output as untrusted data; bound bytes, events and depth, redact secrets and distinguish truncation, timeout, nonzero exit and unknown effects. Drain both streams without deadlock; never execute diagnostic text (122–124). |
| Artifact and extension | Separate packaging from installation, admission and publication. Bind intended output bytes, metadata, provenance and authorized destination. Reject extra entries, link tricks, incompatible version, tampering and missing authority. Verify the bytes actually loaded (125, 127–128). |
| Workflow and cleanup | No blind retry or implicit grant; one bounded deadline, explicit step effects, cleanup receipts, no claim of completion from cancellation alone. Unavailable guarantees stop the operation (126, 128). |

Windows x64 MSVC and glibc Linux x64 GCC/Clang retain the qualified
baseline. No administrator privileges, machine configuration, external
service, private credentials, public endpoints or new paid infrastructure
are approved here. Use disposable hosted environments and test-owned
workspaces. Probe actual runner permissions and containment facilities
before use. Android and Codespaces are access environments, not new
qualification platforms.

Compare dedicated Windows Job supervision with a suitably delegated
Linux process-tree containment facility (for example cgroup v2) in
Task 122. The existing job owner is an implementation reference, not
proof that a new multi-process profile is qualified. A process group
alone does not prove containment if descendants escape. A cooperating
wrapper is an alternative only with independently verified ownership,
limits and cleanup. General untrusted build isolation remains unavailable
until its full required guarantees are demonstrated; refuse instead of
silently selecting a weaker path.

## 4. Tool and dependency alternatives

| Area | Preferred direction for review | Alternatives and tradeoffs |
| --- | --- | --- |
| Build tools | Explicit preinstalled CMake (existing SDK minimum 3.25), Ninja and compatible C/C++ toolchains; CTest for test execution | Reimplementing build tools is disproportionate; other generators/toolchains require later compatibility evidence. Detect the actual version and features rather than approve an untested range. |
| Git | Read-only explicit executable and machine-oriented outputs, with configuration, hooks, external diff, submodules, helpers and network effects controlled | Native Git library increases dependency and compatibility burden; free-form text parsing is fragile. Exact command, flags and output formats belong to 124. |
| Manifest and toolkit | Versioned typed data and a bounded external representation; optional independently consumable utility targets | Reuse pinned JSON parser patterns versus a new minimal format; decide before 120. Keep adapters optional and implementation dependencies private where possible. |
| Hashing | Evaluate the existing Windows CNG and Linux OpenSSL Crypto implementations/pins; reuse a vetted SHA-256 provider with a known-answer test | Explicit external hashing tools add process overhead/trust; implementing cryptography anew increases audit burden. A portable hash library is acceptable only after dependency review. |
| Packaging | Existing archive formats and audited manifest patterns | A new package manager, registry or automatic installation is out of approved scope. Packaging backend and exact profile names belong to 127/129. |

All tool versions, licenses, dependency acquisition and distribution
notices require exact review in their implementing task. No new
dependency, package identity or public API is approved by this preflight.

## 5. Retained measured references

Read the original successful 1.3.0 main Release qualification job logs
from run [53003428294](https://github.com/GProcess/universal-engine/actions/runs/53003428294).
The [external process benchmark contract](../../docs/external-process.md)
compares seven launch/wait/release operations with equivalent direct
native orchestration, initial specification/preparation outside the
interval. The [process benchmark](../../benchmarks/ProcessBenchmarks.cpp)
has 15 startup samples. The [qualification configuration](../../cmake/Qualification.cmake)
requires IPO off for the benchmark profile. Values below are observed
historical references, not new execution in Task 119.

| Toolchain and original job | Direct child min/median/max (microseconds) | Engine child min/median/max (microseconds) | CLI startup min/median/max (milliseconds) | Median CPU (milliseconds), peak resident bytes |
| --- | --- | --- | --- | --- |
| [Linux GCC 14.2.0](https://github.com/GProcess/universal-engine/actions/runs/53003428294/job/164121767410) | 652.536 / 679.127 / 804.656 | 658.940 / 676.324 / 725.230 | 0.677670 / 0.707316 / 0.735312 | 0.681; 4100096 |
| [Linux Clang 19.1.1](https://github.com/GProcess/universal-engine/actions/runs/53003428294/job/164121767543) | 1073.03 / 1088.81 / 1205 | 1076.94 / 1085.81 / 1131.68 | 1.077827 / 1.095841 / 1.251505 | 1.059; 3997696 |
| [Windows MSVC 19.52.37032.0](https://github.com/GProcess/universal-engine/actions/runs/53003428294/job/164121767380) | 12105.3 / 12527.4 / 14243.6 | 12195 / 12510.2 / 13432.7 | 5.142300 / 5.312600 / 5.515000 | 0; 4497408 |

The Windows median startup CPU of zero reflects counter granularity,
not absence of CPU use; median peak commit is 946176 bytes. Separate
external-process allocation measurements for seven operations show
42 allocations and 2079 requested bytes for each Linux reference and
adapter, and 105 allocations and 226527 requested bytes for each Windows
reference and adapter ([MSVC allocation job](https://github.com/GProcess/universal-engine/actions/runs/53003428294/job/164121767412)).
C++ allocation accounting excludes native/OS and child allocations.

Published Runtime compressed archive sizes: GCC 424793 bytes, Clang
317804 bytes, MSVC 366017 bytes. All 22 release assets total 12157383
bytes. These are storage references for the old profiles, not installed
footprint, memory consumption or budgets for the new products.

## 6. Matched M12 measurements and open evidence

Existing child and CLI references cover the relevant already-qualified
primitives. No direct end-to-end M12 configure/build/test/package
reference or new product measurement exists yet. Do not compare a full
build to a startup microbenchmark. In 123, establish the direct-tool
baseline for the exact representative project before evaluating the
integrated path; 128 repeats direct and mediated operations on identical
toolchain, fixture, inputs, environment, filesystem and worker class.
Include 125/127 fixtures when available. Run sequential matched samples
with verified outputs and cleanup; retain individual paired observations,
range and median. Separate clean builds from incremental/no-op builds,
setup from execution, output collection from child CPU/peak memory,
process-tree accounting from host allocations and compressed storage from
installed bytes. Record tool versions, executable identities, actual
parallelism, cache state and limitations. Keep allocation instrumentation
separate and positive controls. No arbitrary timing threshold. Missing
native guarantees or metrics remain open until supported by evidence;
do not infer equivalence from old measurements.

## 7. Next material decisions (proposed, not approved)

Tasks 120 and 121 may start independently once this preflight is
qualified/integrated and their applicable decisions are approved.

| Decision | A (recommended) | B | C |
| --- | --- | --- | --- |
| PW-120-01 — Project representation | Versioned typed owned project model plus bounded strict JSON representation, explicit unknown/duplicate rejection; evaluate existing pinned parser without exporting host internals. | Typed model plus a new bounded line-based format; simpler parser but less interoperability. | Typed model plus a CMake-preset-oriented adapter and separate explicit authority manifest; useful for C++ but narrower generic model. |
| PW-120-02 — Workspace authority | Explicit selected local source/work/output roots, distinct read and write authority, owned disposable staging; support only verified trusted local workspaces at first, refuse unknown ancestry/unsupported guarantees. | One private owned workspace with source copy and separate staged results; stronger ownership but more storage/copy overhead. | Read-only workspace contract initially; defer writing to a later reviewed increment of 120 before dependent tasks. |
| TK-121-01 — Toolkit boundary | Optional independently consumable C++23 Toolkit library and private implementation where needed, dependent on existing Engine primitives, no dependency from Engine or mandatory Development CLI. | Header-oriented utility components where technically justified; higher compile cost and exposure of implementation details. | Small optional libraries per responsibility; finer linking but more packaging/coordination overhead. |
| TK-121-02 — Integrity backend direction | Vetted platform/provider-backed SHA-256, compare existing CNG and OpenSSL Crypto code/pins; explicit optional dependency, known-answer and failure tests. | Select an explicit external hash executable with measured trust and process cost. | Evaluate a portable vetted library with a separate license, maintenance and footprint review. |

Task-specific schema fields, numeric bounds, exact file-handle semantics,
target names, provider versions and tool APIs still require detailed
review. Task 122 must settle process-tree/output supervision and platform
availability before actual tool execution. No new product implementation,
privilege, isolation guarantee or publication is authorized by this
record.
