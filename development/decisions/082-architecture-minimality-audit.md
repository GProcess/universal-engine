# Task 082 — Architecture, Minimality and Dependency Audit

Status: structural audit recorded; Task 083 security qualification follows
after integration. Baseline `7046cef9a4a4d253772281e2c2e285091af430a8`,
tree `82360fb0a22fa62d72d939fba883847141e218c9`. Official version remains
[v0.6.0](https://github.com/GProcess/universal-engine/releases/tag/v0.6.0)
at `dcd04c23f39d92099d65d033941453fc4ea08e94`.

[Approved M08 plan](m08-task-plan.md),
[Task 081 ledger](081-operational-coverage-audit.md) and
[Task 081 closure](https://github.com/GProcess/universal-engine/pull/79#issuecomment-8032766985).
Scope: close G01 structural/minimality assurance, establish architecture
risk dispositions and hand off security boundaries. No new public contract,
package membership, mandatory dependency or product change.

## 1. Exact inputs and method

Git comparison of official 0.6.0 and baseline: two commits ahead, zero
behind, only README.md, development/CONTINUITY.md,
development/decisions/m08-task-plan.md,
development/decisions/081-operational-coverage-audit.md and docs/roadmap.md
changed. The exact native, build, package, example and qualification
sources are unchanged. Retain the applicable
[full exact-release qualification](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031774644),
[corrected manifest](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032224887)
and [publication receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032390481).

Re-read the original GCC Complete artifact 17764225688: provider ZIP
SHA-256 `c5627268d0bcf260b78c0df51b47ffb6b1fe31aa87ad6199474a0a595ee79678`,
ZIP CRC valid, Complete inner SHA-256
`0ea68e28629ec3c4189bce620bc26aae4fff2a98002ac02e7b5a6434954b2efa`.
Reconstructed Git trees using standard Git blob and tree hashing
(SHA-1 of type, byte length, NUL and content, tree entries sorted by
Git name/directory ordering with regular file mode 100644).
Actual archive bytes reproduce the exact baseline trees:

| Path | Files | Reconstructed and Git tree SHA |
| --- | ---: | --- |
| include/ue | 96 | 1949b2cafc4cdb8370510b7d3c1ba1ed08fcd014 |
| examples/sdk-consumer | 97 | be6b9aeea272277f7242736770fe119b1f30883b |

All 96 headers and 97 example files inspected as a verified source
inventory. All five private core files (four translation units and
ReadUpTo.hpp), app/Main.cpp, CMakeLists.txt, install/export configuration
and qualification wiring retrieved at exact baseline. For dependency
graph, parse literal preprocessor include directives in the full 96
header inventory, resolve ue/ paths, and union conditional branches;
all targets exist, no nonliteral include directive found. Use directed
strongly connected components and self-loop checks on header graph
and quotient by first directory under ue/ (Version.hpp separate).
This is a conservative static include graph, not a call graph, C++
template-instantiation graph or exhaustive runtime dependency analysis.

## 2. Actual include graph

| Group | Headers | Direct other groups included |
| --- | ---: | --- |
| Version.hpp | 1 | — |
| abi | 5 | — |
| foundation | 2 | — |
| information | 12 | version, foundation |
| contract | 8 | version, foundation, information |
| contributions | 6 | version, contract, foundation, information |
| authority | 4 | contract, contributions, foundation, information |
| execution | 11 | authority, foundation, information |
| invocation | 4 | authority, contract, contributions, foundation, information |
| boundary | 3 | version, execution, foundation, information |
| composition | 4 | contract, contributions, execution, foundation, invocation |
| extension | 16 | version, abi, contributions, execution, information, invocation |
| process | 3 | boundary, contributions, execution, foundation, information, invocation |
| instance | 5 | boundary, invocation, process |
| isolation | 8 | version, boundary, execution, foundation |
| resource | 4 | authority, boundary, invocation, isolation |

96 headers, 280 distinct internal include edges, 16 groups (15
directories plus Version.hpp), 53 distinct cross-group edges.
Zero nontrivial SCCs or self-loops at either level. Longest literal
header path has 17 vertices (16 edges), from
[ue/composition/RecursiveExecution.hpp](../../include/ue/composition/RecursiveExecution.hpp) via control/sequence,
invocation, contribution and contract headers to information identity
and foundation result. This illustrates dependency depth, not runtime
call count or a measured compile-time defect.

```mermaid
flowchart TD
    Resource["Resource mediation"] --> Isolation
    Resource --> Invocation
    Isolation --> Boundary
    Instance["Independent instances"] --> Process
    Instance --> Boundary
    Process --> Invocation
    Process --> Boundary
    Extension["Optional extension adapters"] --> Invocation
    Extension --> ABI["C ABI"]
    Extension --> Execution
    Composition --> Invocation
    Composition --> Execution
    Boundary --> Execution
    Invocation --> Authority
    Invocation --> Contributions
    Execution --> Authority
    Authority --> Contributions
    Contributions --> Contract
    Contract --> Information
    Information --> Foundation["Foundation / version"]
    CLI["Explicit CLI"] --> Core["Compiled core: four translation units"]
    Core --> Foundation
```

The diagram is a selected readable dependency projection; the table
is the complete group adjacency inventory. In particular grouping by
directory does not imply a mandatory runtime module or initialized object.

## 3. Mandatory core and actual binary imports

[CMakeLists.txt](../../CMakeLists.txt) defines ue_core STATIC, alias ue::core,
public C++23 and include path, private version definitions/source
include path, no target_link_libraries dependency. Its only four
translation units are [src/Version.cpp](../../src/Version.cpp),
[src/foundation/Error.cpp](../../src/foundation/Error.cpp), [src/behavior/ReadUpTo.cpp](../../src/behavior/ReadUpTo.cpp)
and [src/authority/FileReadAccess.cpp](../../src/authority/FileReadAccess.cpp). The private
[src/behavior/ReadUpTo.hpp](../../src/behavior/ReadUpTo.hpp) declares the stream operation.
Their UE public include closure is exactly Version.hpp,
foundation/Error.hpp, foundation/Result.hpp and authority/FileReadAccess.hpp.
The CLI [app/Main.cpp](../../app/Main.cpp) directly selects version/help/read and
uses a bounded 4096-byte read buffer; no implicit network startup,
global registry, scheduler or background service is initialized.
Native read and error/result ownership use C++ standard facilities.
No claim of zero CRT/OS dependencies.

Read the original normal distribution ZIPs (all three provider hashes
and ZIP CRC checks match the corrected receipt), verify runtime/SDK
sidecars against actual inner bytes, inspect actual executable imports
(readelf -d for ELF and objdump -p for PE) and static archives (ar t).
No downloaded executable was run.

| Normal profile | Runtime executable bytes | Static library bytes | Direct executable imports |
| --- | ---: | ---: | --- |
| Linux GCC 17764225688 | 30288 | 16832 | libstdc++.so.6, libgcc_s.so.1, libc.so.6 |
| Linux Clang 17764235514 | 24784 | 12360 | libstdc++.so.6, libm.so.6, libgcc_s.so.1, libc.so.6 |
| Windows MSVC 17763669400 | 45568 | 271014 | MSVCP140.dll, VCRUNTIME140.dll, VCRUNTIME140_1.dll, KERNEL32.dll, api-ms-win-crt heap/stdio/filesystem/string/runtime/math/locale |

All three libraries have exactly four archive members corresponding to
Version, Error, ReadUpTo and FileReadAccess. GCC undefined-symbol
inspection (nm -u) is consistent with the C++ standard library,
runtime/exception support, libc and internal UE references; no crypto
or network symbol requirement. No direct crypto, socket or database
library import found in the three executables. This does not prove
absence of every possible OS-mediated network effect (G03), nor
transitive system-library behavior. Raw executable and library sizes
are observations, not budgets; G05 establishes resource requirements.

## 4. Optional dependency separation and actual SDK checks

| Selected path | Dependencies and scope | Evidence |
| --- | --- | --- |
| Compiled core / ordinary consumer | C++23 standard toolchain and native runtime only | [cmake/Install.cmake](../../cmake/Install.cmake), [cmake/UniversalEngineConfig.cmake.in](../../cmake/UniversalEngineConfig.cmake.in) export ue::core with no INTERFACE_LINK_LIBRARIES |
| Native concurrency and bounded waiting | Standard thread facilities; consuming threaded target links Threads::Threads privately | [ue/execution/ExecutionWorker.hpp](../../include/ue/execution/ExecutionWorker.hpp), [SDK/CMakeLists.txt](../../examples/sdk-consumer/CMakeLists.txt) |
| C ABI | C-compatible headers; C compiler/producer only when selected or in qualification fixtures | [SDK/NativeAbi.cmake](../../examples/sdk-consumer/NativeAbi.cmake); project starts LANGUAGES CXX |
| Native trusted loading, activation, publication, lifetime and replacement | Linux OpenSSL Crypto + platform dynamic-loader libraries; Windows bcrypt/CNG; Threads only where selected by consumer | [ue/extension/NativeLoader.hpp](../../include/ue/extension/NativeLoader.hpp), [ue/extension/detail/NativeLoaderLinux.hpp](../../include/ue/extension/detail/NativeLoaderLinux.hpp), [SDK/NativeLoader.cmake](../../examples/sdk-consumer/NativeLoader.cmake), [SDK/NativeLifetime.cmake](../../examples/sdk-consumer/NativeLifetime.cmake) |
| Local process and framing | Native process/IPC functions, Windows advapi32 for applicable fixture; selected local instance uses platform crypto (Linux kernel facilities, Windows bcrypt) and threads | [SDK/ExternalSession.cmake](../../examples/sdk-consumer/ExternalSession.cmake), [SDK/LocalInstance.cmake](../../examples/sdk-consumer/LocalInstance.cmake) |
| Native isolation and mediated resource | Linux kernel features, Windows LPAC/Job and advapi32/bcrypt/userenv/ole32 on relevant native consumer | [SDK/LinuxNative.cmake](../../examples/sdk-consumer/LinuxNative.cmake), [SDK/WindowsLpac.cmake](../../examples/sdk-consumer/WindowsLpac.cmake), [SDK/ResourceControl.cmake](../../examples/sdk-consumer/ResourceControl.cmake) |
| Remote interaction | Explicit optional ue::remote import/component, OpenSSL SSL + Crypto and Windows ws2_32; threaded consumer separately links Threads | [cmake/UniversalEngineConfig.cmake.in](../../cmake/UniversalEngineConfig.cmake.in), [SDK/RemoteInstance.cmake](../../examples/sdk-consumer/RemoteInstance.cmake) |

Only three headers directly include OpenSSL: instance/RemoteSession.hpp,
instance/detail/RemoteTls.hpp and extension/detail/NativeLoaderLinux.hpp.
The TLS header is reachable only from RemoteEndpoint and RemoteSession.
NativeLoaderLinux.hpp is reachable from NativeLoader, Activation,
ExtensionLoading, NativeLifetime, NativePublication and NativeReplacement.
Neither branch is reachable from the four core public root headers.
OpenSSL is not exclusively a TLS dependency; Linux native loading
uses EVP SHA-256 for the approved integrity profile. This is a
documented existing dependency, not a new deviation. Full default
developer builds with BUILD_TESTING enabled can require OpenSSL Crypto
even when UE_BUILD_REMOTE_INTERACTION is OFF because of native-loader
fixtures. Do not equate developer test dependencies with core dependencies.

Five SDK archives checked: GCC, Clang, MSVC normal and GCC/MSVC library-only.
Provider ZIP SHA-256/CRC and inner sidecars checked; 222 files per SDK,
zero bin/ paths, all 96 installed headers equal to GCC baseline after
CRLF normalization where applicable. Normal and library-only SDKs export
only ue::core STATIC IMPORTED with cxx_std_23 and relocated include
directory; no mandatory link interface. Both library-only archives
contain exactly the same four object member names as their normal
compiler profile. GCC library-only 17762389778 outer SHA-256
`53478275394d683576e2f2ca908a2faf150e8f2cf46ffb980aa083c6f72d6dd0`,
inner SHA-256 `e5d0288c9bb73459edee97c61b9d2a5c8ea021adce6abe65d4653b332da30241`;
MSVC library-only 17763209890 outer SHA-256
`3423118c86d3b05146d11eeead9b8cda3cdccb313b41c2d09c04db0a6a35aa73`,
inner digest as qualified in M07 receipt.

New independent configuration-only test on all five original SDKs:
CMake 3.31.6, temporary relocated prefix, original lib/ and generated
package files, empty include directory placeholder; project LANGUAGES
NONE, find_package(UniversalEngine 0.6.0 EXACT CONFIG REQUIRED PATHS
prefix NO_DEFAULT_PATH), CMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE and
CMAKE_DISABLE_FIND_PACKAGE_Threads=TRUE. Require ue::core STATIC_LIBRARY,
cxx_std_23, relocated include path, no link interface, no ue::remote,
OpenSSL::Crypto or Threads::Threads targets. All five actual CMake
configuration executions exit 0. This verifies import independence,
including the MSVC metadata on Linux; not a new Windows build,
cross-toolchain link, ABI test or execution of the imported libraries.
Header contents independently verified above, not used in that probe.

Retained exact official main option-job results (run 51574002835):
[GCC](https://github.com/GProcess/universal-engine/actions/runs/51574002835/job/159399487074),
[Clang](https://github.com/GProcess/universal-engine/actions/runs/51574002835/job/159399487059),
[MSVC](https://github.com/GProcess/universal-engine/actions/runs/51574002835/job/159399487031).
All three option jobs completed successfully, without-app inventory
80/80 and passing tests each, library-only 0/0 (intentionally no tests
in minimal build), without-tests configured and qualified. GCC/MSVC
actual library-only distribution and independently built extracted SDK
consumption passed, including selected optional examples; Clang
library-only build passed but no separate Clang library-only distribution
was produced by the approved matrix. The historical tests are actual
operational evidence; the configuration probe is new structural evidence.
No repeat native build or additional distribution claim.

## 5. Minimality validation and justified shared state

The sixteen constraints from
[implementation architecture §17](../../docs/implementation-architecture.md#17-minimality-validation)
are checked against actual source, graph, CMake and binary evidence.

| Mechanism | Mandatory? | Evidence / boundary |
| --- | --- | --- |
| Global engine singleton | No | Four core translation units; no mandatory runtime object or initialization service. |
| Global object registry | No | Caller-owned ContributionCatalog and PointCatalog, explicit spans/scopes. Native retention is a bounded safety store, not a discovery registry. |
| Universal scheduler | No | Explicit owned ExecutionWorker and caller-selected deferred adapter; no central scheduler. |
| Global event bus | No | Caller-owned EventSource and bounded waiting adapter. |
| Universal serialization | No | Frame is a selected boundary format; direct C++ paths do not serialize. |
| Universal object representation | No | Native values and explicit semantic/dynamic representation; direct typed path remains available. |
| Dependency injection framework | No | Explicit references, function objects, policies and selected catalogs; no framework dependency. |
| Garbage collector | No | RAII, explicit ownership, retained lifetime only for safety where required. |
| Mandatory database | No | No core storage engine; native file read is an explicit operation. |
| Proprietary scripting language | No | Typed composition is independent of syntax. |
| Universal virtual machine | No | Native and selected isolated execution paths; no VM dependency. |
| Central coordinator | No | Explicit peer identities and sessions; no mandatory central registry/coordinator. |
| Permanent background service | No | CLI exits after selected action; workers start explicitly. |
| Mandatory package manager | No | Core CMake package and compiler/standard library; no mandatory external manager. |
| Mandatory network stack | No | Remote target is opt-in; local transports and peer operations selected by host. |
| Global logging infrastructure | No | Error/results and CLI explicit output; confidentiality/no telemetry remains G03. |

Explicitly distinguish absence of mandatory global infrastructure
from absence of all static objects. Representative global/static
data inspection across the headers and core found:

- Error.cpp function-local immutable error category; Value.hpp
  per-type static const operations table. These are native lifetime
  and dispatch mechanisms, not universal registries.
- LocalEndpoint.hpp Windows CreatePair function-local atomic sequence
  for local endpoint naming. It is not a permanent worker, global
  bus or coordinator.
- NativeLoader.hpp detail::NativeRetention() function-local static
  SNativeRetention, atomics and bounded array. NativeLoadTypes.hpp
  defines 128 retained attempt slots and 256 MiB protected-content
  budget across the selected adapter's loaders. Reserve charges
  bytes and slots before actual attempt and refuses exhaustion.
  The bounds cover retained artifacts, not arbitrary native allocation.
  The state is intentionally retained to avoid unsafe unload or
  cleanup of code/imports that may have executed. No core source
  includes it; it is not a lookup catalog or mandatory singleton.
  Preserve the existing
  [approved native loading behavior](../../docs/native-extension-loading.md)
  and lifetime policy; do not remove safety state for cosmetic
  minimality. Audit trust, quotas, native lifetime/concurrency and
  teardown in G02/G05/G07.
- Optional Windows socket startup/cleanup is tied to Socket lifetime,
  and worker jthread construction to explicit Start. Native OS/CRT
  state exists; no universal guarantee of zero global state or
  zero resource cost.

The approved architecture remains justified by actual structural
evidence. No unnecessary mandatory mechanism or structural cycle
requiring redesign was demonstrated in this audit.

## 6. Bootstrap, ownership and architecture risks

DependencyPlan::Resolve in [ue/extension/Dependencies.hpp](../../include/ue/extension/Dependencies.hpp)
takes a caller-supplied span of TrustAssessment, bounds candidates
at 128, sorts and rejects duplicate identities, builds required
edges first, detects required cycles through reachability and omits
optional cycle-forming edges rather than invalidating required
ordering. Ordered approved metadata bootstraps the loader; native
modules do not supply the initial mandatory loader. The representative
additional loader is itself a selected extension over the established
trust, loading, activation and publication path.

AR-07 evidence: [SDK/ExtensionDependenciesConsumer.cpp](../../examples/sdk-consumer/ExtensionDependenciesConsumer.cpp) TestGraph
exercises required cycle rejection, ambiguous identity and optional
cycle omission; [SDK/NativeReplacementConsumer.cpp](../../examples/sdk-consumer/NativeReplacementConsumer.cpp)
TestIntegratedDependencies refuses cyclic plan before loading;
historical [M05 closure](https://github.com/GProcess/universal-engine/pull/52#issuecomment-7933026842)
and [M07 closure](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031774644)
include actual native and SDK exercises.
AR-02 evidence: [tests/ContributionResolutionTests.cpp](../../tests/ContributionResolutionTests.cpp)
TestDuplicate, TestAutomaticAmbiguous, TestAutomaticPreference and
TestAutomaticSnapshot; [SDK/PointConsumer.cpp](../../examples/sdk-consumer/PointConsumer.cpp) duplicate point,
association, ambiguous resolution and stale binding rejection.
Catalogs and scopes are host/caller-owned; no implicit authority from
equal identities. Preserve exact historical scope. Structural
mitigations established; security collision/provenance adversarial
review in G02 and versioned compatibility review in G07 still required.

Ownership review: Value owns/borrows explicitly, SemanticValue binds
validated native representations, catalogs own registrations but
borrow definitions under contract, point scopes use shared anchors,
ExecutionWorker owns jthread, NativeLoader owns a selected plan and
native retention protects uncertain lifetime; ActivationCoordinator
tracks leases, NativeLifetime/NativeReplacement quiesce/retire.
No raw-pointer safety proof for arbitrary native code; trusted host
callbacks, valid spans and appropriate synchronization remain
contractual preconditions. AR-01/03/04/08 remain assigned to 083,
AR-05 to 086, AR-06 to 086/089, AR-09 to 084/087 and AR-10 to 089/090.
No risk is universally eliminated.

## 7. Security handoff boundary inventory

The following B01–B13 identifiers are audit-local, not new public
contracts. Each identifies actual source and trust/ownership crossing.
Task 083 must refine threats, prohibited effects, positive and negative
oracles and applicable security tests. Do not treat successful
compilation, graph analysis or error return alone as protection.

| ID | Boundary | Source anchors | Applicable review focus | Owner |
| --- | --- | --- | --- | --- |
| B01 | Caller → owned/borrowed data and contracts | [ue/information/SemanticValue.hpp](../../include/ue/information/SemanticValue.hpp), [ue/contract/ContractCompatibility.hpp](../../include/ue/contract/ContractCompatibility.hpp) | Caller-owned value/reference and explicit compatible binding; validation, exception and borrowed lifetime | 083/086 |
| B02 | Host issuer → protected resource/effect | [ue/authority/AuthorityGrant.hpp](../../include/ue/authority/AuthorityGrant.hpp), [ue/invocation/ProtectedInvocation.hpp](../../include/ue/invocation/ProtectedInvocation.hpp) | Issuer-controlled scope, revocation and effect-time mediation; real file owner, no effect on refusal | 083/086 |
| B03 | Caller → catalog/resolution/custom point | [ue/contributions/ContributionCatalog.hpp](../../include/ue/contributions/ContributionCatalog.hpp), [ue/extension/ExtensionPoints.hpp](../../include/ue/extension/ExtensionPoints.hpp) | Caller-owned scopes, duplicate and stale identities, selected membership, no global lookup | 083/086 |
| B04 | Trusted metadata/plan → native image | [ue/extension/Trust.hpp](../../include/ue/extension/Trust.hpp), [ue/extension/NativeLoader.hpp](../../include/ue/extension/NativeLoader.hpp) | Host trust and immutable artifact preparation before execution; dependency plan and native imports, retained attempts | 083/087 |
| B05 | Native C producer ↔ host activation/publication | [ue/extension/Activation.hpp](../../include/ue/extension/Activation.hpp), [ue/extension/NativePublication.hpp](../../include/ue/extension/NativePublication.hpp) | C ABI negotiation, callbacks, coherent publication, cleanup, producer allocation ownership | 083/087 |
| B06 | Active native generation → replacement/retirement | [ue/extension/NativeReplacement.hpp](../../include/ue/extension/NativeReplacement.hpp), [ue/extension/NativeLifetime.hpp](../../include/ue/extension/NativeLifetime.hpp) | Tracked leases, quiescing, callbacks, retained mappings, untracked borrow refusal; trusted non-reentrant host | 083/087 |
| B07 | Owner → execution worker and bounded interaction | [ue/execution/ExecutionWorker.hpp](../../include/ue/execution/ExecutionWorker.hpp), [ue/execution/FlowControl.hpp](../../include/ue/execution/FlowControl.hpp) | Explicit start, completion distinct from termination, join, cancellation/deadlines, queue lifetime and saturation | 083/085/086 |
| B08 | Composition / selected extension → subordinate operation | [ue/composition/RecursiveExecution.hpp](../../include/ue/composition/RecursiveExecution.hpp), [ue/extension/ExtensionExecution.hpp](../../include/ue/extension/ExtensionExecution.hpp) | Bounded recursion, selected providers, contract/authority/lease and intermediate failure; no global scheduler | 083/086 |
| B09 | Native host → child process/byte framing | [ue/process/ExternalProcess.hpp](../../include/ue/process/ExternalProcess.hpp), [ue/boundary/Frame.hpp](../../include/ue/boundary/Frame.hpp) | Explicit trusted process policy, descriptor inheritance, malformed lengths before allocation, EOF/partial progress | 083/084/087 |
| B10 | Host admission → isolated native subject | [ue/isolation/WindowsLpac.hpp](../../include/ue/isolation/WindowsLpac.hpp), [ue/isolation/LinuxNative.hpp](../../include/ue/isolation/LinuxNative.hpp) | Separate OS confinement and limit prerequisites, no weak fallback, actual prohibited-effect controls | 083/084 |
| B11 | Isolated subject → mediated resource service | [ue/resource/ReadSession.hpp](../../include/ue/resource/ReadSession.hpp), [ue/resource/LinuxRead.hpp](../../include/ue/resource/LinuxRead.hpp) | Pinned resource ownership, explicit authority, budget, replay and failure; Windows counterpart likewise | 083/084 |
| B12 | Peer → local/remote independent instance | [ue/instance/LocalSession.hpp](../../include/ue/instance/LocalSession.hpp), [ue/instance/RemoteSession.hpp](../../include/ue/instance/RemoteSession.hpp) | Explicit identity/authentication, replay/correlation and bounded frames; optional TLS and secret handling, uncertain interruption | 083/084/087 |
| B13 | CLI/SDK consumer → output and dependency boundary | [app/Main.cpp](../../app/Main.cpp), [cmake/UniversalEngineConfig.cmake.in](../../cmake/UniversalEngineConfig.cmake.in) | Local explicit operation and stdout/stderr, no automatic network; selected import/consumer dependencies and confidentiality | 083/088 |

Complementary mechanisms include [ue/extension/ExtensionAuthority.hpp](../../include/ue/extension/ExtensionAuthority.hpp),
[ue/extension/ExtensionInteraction.hpp](../../include/ue/extension/ExtensionInteraction.hpp),
[ue/extension/ExtensionLoading.hpp](../../include/ue/extension/ExtensionLoading.hpp),
[ue/resource/WindowsRead.hpp](../../include/ue/resource/WindowsRead.hpp),
[ue/isolation/Admission.hpp](../../include/ue/isolation/Admission.hpp),
[ue/instance/detail/RemoteTls.hpp](../../include/ue/instance/detail/RemoteTls.hpp) and
[ue/boundary/LocalEndpoint.hpp](../../include/ue/boundary/LocalEndpoint.hpp). Scope the native trust boundary
before any dynamic execution, distinguish actual confinement from
admission metadata, observe absence of prohibited effects and evaluate
confidentiality including default no telemetry (G02/G03). No untrusted
native fallback or new isolation policy authorized.

## 8. G01 disposition and limitations

G01 structural audit criteria: complete source/header and module graph,
cycle analysis, explicit link/import dependencies, minimal and complete
SDK/configuration evidence, ownership and boundary inventory and
justified existing shared state. All satisfied by evidence above.
G01 closed at this baseline scope after audit integration and applicable
documentation qualification. No source correction justified by observed
evidence; do not introduce a new module framework or split interfaces
solely for the graph. G02–G10 remain open; any later demonstrated
mandatory structural defect reopens the affected finding and evidence.
G01 is not a proof of all runtime dependencies, template instantiation
cost, concurrency safety, security, universal portability or final
resource budgets. No native test rerun, new package reconstruction,
downloaded binary execution or new controlled performance claim.

Task 083 next: Security, Privacy and Failure Containment Qualification
(G02/G03), using the above boundary inventory and Task 081 ledger.
Material security mechanisms, public contracts and revised guarantees
retain their separate maintainer approval gate.
