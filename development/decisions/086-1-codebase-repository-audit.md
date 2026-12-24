# Task 086.1 — Whole-Codebase and Repository Audit

Status: audit and findings ledger prepared for protected integration;
no implementation refactoring or public interface freeze yet.
Exact baseline main `bcac620ef07cbb907d159205f11137932b23ccdb`, tree
`6c4d8d385d660d4f9e59a63c9af7a7d2ba7fffaf`. Version 0.6.0 unchanged.
[Approved M08 quality amendment](m08-task-plan.md#approved-v1-quality-amendment),
[planning gate closure](https://github.com/GProcess/universal-engine/pull/84#issuecomment-8035705122),
[initial inventory and branch checkpoint](https://github.com/GProcess/universal-engine/pull/84#issuecomment-8035807791).
G06 and parent Task 086 remain open. No destructive operation authorized.

## 1. Scope, method and evidence

Inventory every tracked path and inspect its contents by category.
Use the exact base tree, not a local maintainer checkout or a stale
feature branch. Distinguish machine-assisted inventory, lexical and
structural analysis, targeted semantic source review and actual
execution from an exhaustive line-by-line semantic or formal proof.
Review the responsibilities, names, dependency/lifetime boundaries,
duplication, test/tooling structure, observed resource/security scope
and developer experience. The complete file-level content corpus was
accessed for this audit: source and fixture counts and lexical scans,
build/configuration and policy structure, document identity/headings,
and selected detailed cross-boundary reviews. This is not a new
whole-project static analyzer run, complete coverage measurement,
per-function dead-code proof or full qualification matrix. Those are
separate 086.4/086.5 gates. No absence-of-defects claim.

Existing [coverage](081-operational-coverage-audit.md),
[architecture/minimality](082-architecture-minimality-audit.md),
[security](083-security-privacy-qualification.md),
[platform](084-platform-qualification.md) and
[performance](085-resource-performance-qualification.md) evidence
remains applicable to unchanged inputs. [Coding standards](../../docs/coding-standards.md),
[implementation architecture](../../docs/implementation-architecture.md)
and [operational architecture](../../docs/operational-architecture.md)
remain governing. No speculative design change or universal runtime
dependency proposed. Preserve exact underlying behavior and negative
oracles; reopen affected G01–G05 whenever transitive changes require.

## 2. Exact inventory

The recursive Git tree is not truncated. 511 tracked regular 100644
blobs, 4,947,230 bytes summed by path, not Git disk usage or installed
footprint. No case-fold path collision, symlink, executable file mode,
submodule or generated/binary candidate matching build/out/__pycache__/.vs
directories and object, library, executable, archive, bytecode, log,
temporary or backup suffixes. This is a tracked-path screen, not proof
that no untracked/local files exist or every text file is necessary.
All file content is project-owned or retained license/governance text;
licensing and supply chain qualification remain G08.

| Root group | Blobs | Examination |
| --- | ---: | --- |
| Root | 9 | Conventions, ignore/attribute policy, presets, root build, README/license/governance |
| .github | 20 | All content fetched, policy/workflow/script structure and quality gate inventory |
| app | 1 | CLI translation unit, explicit file read and outcome handling |
| benchmarks | 101 | All content fetched, timing/allocation/reference structure and lexical screen; targeted duplicate harness review |
| cmake | 5 | All content fetched, install/package/qualification/configuration structure |
| development | 52 | All content fetched, decision/history/continuity inventory and relevant approved gates |
| docs | 69 | Exact archived bytes for 68, current roadmap fetched; document inventory and relevant canonical standards/contracts |
| examples | 97 | Exact tree recovered, source/fixture/CMake scan and targeted semantic review |
| include | 96 | Exact tree recovered, all headers scanned and standalone compilation probe |
| probes | 2 | Feasibility probe source/build, not runtime guarantee |
| src | 5 | Four compiled translation units and one private header reviewed |
| tests | 54 | All content fetched, assertion/helper and lexical screen, selected semantic controls |
| Total | 511 | Complete tracked inventory and content access |

Extensions: 175 cpp, 141 hpp, 4 c, 4 h, 123 md, 30 cmake,
12 py, 7 txt (including CMakeLists.txt), 6 yml; one each
clang-format, editorconfig, gitattributes, sh, ps1, gitignore, json,
in and extensionless LICENSE. C/C++ formatting corpus 324 files.
The 96 installed headers contain 92 hpp and four C ABI h files.

The actual audited GCC Complete artifact 17771589922 outer SHA-256
`52d1f480279d1c6b719ad12842a420fc69136b18ba827a2bc6177f9bf261023c`
was re-used, not rebuilt. Reconstructed Git trees using actual
archived file bytes, regular mode and Git blob/tree encoding:

| Subtree | Actual reconstructed SHA | Baseline match |
| --- | --- | --- |
| include (96) | 926ce6f0a545bec0ff1fc3c3160a6720f782a28f | Exact |
| examples (97) | 37daa96ade68b8b0bad626d660577cb7bfad20c8 | Exact |
| docs (69, current roadmap substituted by its verified blob ID) | c2c8218c89a17b48f4d973e5a88ae75571da0714 | Exact |

Archive docs tree before substituting the current roadmap blob
`374d67d0040639e08904c4f3cc142f09db4a3f5c` was
`c89213bdd3632cb171b300ea386b87bb397b763d`.
The other 68 archived documents match current Git tree exactly.
All other technical and development contents were fetched at the
pinned revision in bounded batches; matching returned blob identities
checked for the test/benchmark/development/workflow and build
inventories. Retained archive and actual source identities, not
inference from file names. Headers and examples total 25,857 and
21,160 lines respectively in the scanned files (C++ header line
count excludes four C ABI headers). No TODO/FIXME/HACK/XXX token
found in the scanned headers, examples, tests or benchmarks; absence
of such markers is not absence of technical debt.

Largest review candidates: root CMakeLists.txt 92,657 bytes/2,695
lines; examples/sdk-consumer/Main.cpp 86,960 bytes; tests/
ProtectedInvocationTests.cpp 58,328 bytes/1,355 lines;
examples/sdk-consumer/DynamicFoundation.cpp 49,512 bytes;
tests/ProtectedAuthorityTests.cpp 48,548 bytes/1,092 lines;
include/ue/process/ExternalProcess.hpp 40,026 bytes.
Size is a prioritization signal, not a defect or arbitrary split rule.

## 3. Responsibilities and boundaries

The core remains four translation units (Version, Error, ReadUpTo,
FileReadAccess), private behavior header and optional app. Native
providers, representations, contracts, contributions, authority,
execution, extension, boundary, process, resource, instance and
composition mechanisms are selectively used through headers. The
existing exact include graph and no mandatory infrastructure evidence
from 082 remain; 083 changed tests, 084 documentation, 085 benchmark
and qualification inputs, and the planning amendment documentation.
Verified current include and example trees; do not infer fresh native
performance from this audit. Preserve approved native direct path,
explicit borrowing and ownership, selected workers, bounded structures,
live authority recheck, native isolation refusal and no mandatory
network/registry/scheduler. No new structural necessity to fragment
ue_core or migrate all templates into compiled sources was established.

Production sharing review found repeated security-relevant scalar
description/contract validation and framing between distinct optional
profiles. Exact 15-nonblank-line windows after whitespace normalization
identified 136 overlapping matching windows in LocalSession/RemoteSession,
40 in FramedEndpoint/RemoteSession and 24 in ExternalSession/
NativePublication. These are overlapping lexical windows, not lines
saved or proof of semantic equivalence. Detailed inspection confirmed
common message validation and scalar shape/identity/declaration checks;
transport, trust, role, profile-specific authority and cleanup remain
different. Only extract truly equal invariant checks behind narrow
internal functions; do not unify HMAC with TLS or change wire identities.
Review other repeated constructs by ownership/semantics, not cosmetic
fingerprints. No generic framework or global abstraction justified.

The public/implementation distinction is not fully encoded in installed
paths: eight files physically under detail/ and multiple internal
namespaces are reachable via headers; 40 hpp contain a detail namespace
declaration. They are necessary implementation dependencies, not all
stable public interfaces. Keep required files installed and classify
stability in 086.5. Examples include direct detail calls for test
oracles (LocalTransportConsumer, ResourceControlConsumer,
IsolationConsumer); distinguish test/reference examples from supported
tutorial APIs in 089 rather than removing those controls.
The approved architecture's illustrative directory tree is explicitly
non-prescriptive. Retain the current organization wherever it serves
actual responsibilities.

## 4. Branch 071 reconciliation

Remote branch task-071-composition-contracts has exact head
`74b2eb1d7d96652bdf3f975fb95a9a708fd3c7a2`, tree
`bc60e5754d11322013ec8c4811e2f95f1c6917fc`, parent
`3ed5ef6b9b24df7bb40377266fb072af73c28ccb`.
The actual merged [PR 68](https://github.com/GProcess/universal-engine/pull/68)
used feature/071-composition-contracts, head
`476d715ab07195bb3de845834bcd59da9d424fd0`, integrated
`e986b73c3595f60353fa2fd5c00f3ffb327e4b00`, tree
`00278e37052d371e1da02b4cc64aa3740d5dfcfd`, same parent.
The residual ref is divergent, not an ancestor or identical tree.
All twelve changed paths differ from the actual integration:
root CMake, benchmark source, Install/Package/Qualification,
continuity, decision, composition docs, roadmap, DynamicFoundation,
CompositionDefinition and old tests/CompositionTests.cpp (absent
from main). The active implementation has different names and
a separately built installed consumer and reference benchmark.
Do not merge or cherry-pick the obsolete implementation, or claim
that branch deletion is safe merely because Task 071 closed.

Reviewed old structural test cases against current
[CompositionConsumer](../../examples/sdk-consumer/CompositionConsumer.cpp),
[fixture](../../examples/sdk-consumer/CompositionFixture.hpp) and
[definition](../../include/ue/composition/CompositionDefinition.hpp).
Current tests already cover owned names, move invalidation, invalid
node/link/port, cycles, fan-out/pass-through, optionality, wrong
association, declaration coverage and bounds. Old rvalue Nodes/Links
tests map to current Nodes/Connections, whose rvalue overloads are
deleted. Current Interface returns optional ContractView by value
borrowing stable external contract facets, not a pointer to the
definition's own storage: the old assertion forbidding rvalue
Interface is not transferable. Preserve current documented lifetime
requirements; review in 086.5, not a silent contract change.

Independent adapted probe compiled and linked with GNU 14.2.0,
C++23 -O2 -Wall -Wextra -Wpedantic -Werror, original audited GCC
SDK headers/examples and libue_core.a, no product changes. Source
SHA-256 `caae74afb12f604e8d9ccc73b5dc5e111862edcc6c83a155177d346f1d85acca`.
Compile-time concepts verify rvalue Nodes and Connections are
unavailable and Interface's returned type is optional ContractView.
Eight explicit runtime assertions passed (exit zero):
exact {2,3,6,4096,0} structural budgets for a two-node three-link
chain; exact binding accepted; distinct contract with equal ID,
version and exact representation refused; same identifier wrong
property kind refused; effect cannot substitute authority; exact
authority declaration accepted structurally; missing parent
declarations refused; no content validation callback.
These are new independent focused observations, not permanent
qualification tests or proof of all declaration combinations.

Disposition F001: retain remote branch untouched as a reference
until 086.4 reconciles these cases into permanent current-API tests
and verifies the applicable toolchains. Then record the disposition
of useful unique content and obtain specific maintainer permission
before removing the exact unchanged ref. If it has changed, repeat
the comparison. No deletion, rename, force update or merge now.
The ref does not block the rest of the audit or refactoring.

## 5. Complementary header probe

Actual GCC 14.2.0 Linux x64, C++23, -Wall -Wextra -Wpedantic -Werror,
-fsyntax-only; each hpp is the first and only include of its own
translation unit with empty main. All 92 hpp attempted, 91 passed.
The single diagnostic was expected platform applicability:
ue/extension/detail/NativeLoaderWindows.hpp includes windows.h
and is a Windows-specific implementation header. Do not count
that as a Linux public-interface failure or claim Windows success.
Four C ABI h headers (Activation.h, Contribution.h, Extension.h,
Lifetime.h) each passed separate GCC C11 syntax-only warnings-as-
errors probes. No linking, instantiation of every template,
MSVC/Clang, arbitrary target or all-optional-dependency promise.
Actual probe report SHA-256
`6740c4a807b483efb137528132a75a5d6235e3a304b9517fba592e1b8e9f06b3`.
086.4 must define platform/dependency applicability and permanently
qualify every installed supported public header with independent
consumer and both positive/negative controls as appropriate.
No public header path removed or renamed.

## 6. Findings ledger and correction order

Priority High denotes a mandatory review/qualification finding
before V1, not necessarily a demonstrated security vulnerability.
Medium denotes concrete maintainability/convention work whose
justified disposition is required; Low denotes scoped cleanup or
a nonblocking review candidate. Keep stable IDs. No unproven
defect is promoted to a confirmed runtime bug. Each owner must
record actual resolution, evidence or explicit nonblocking debt
before its parent gate closes.

| Finding | Priority / kind | Exact observed basis | Owner and proposed disposition | Impacted evidence / guard |
| --- | --- | --- | --- | --- |
| 086.1-F001 | Medium / divergent ref and regression coverage | Section 4, distinct Task 071 tree and old test file, eight current-API probe assertions pass | 086.4 port relevant regression oracles, then request specific branch-cleanup approval; keep ref until then | Composition, binding, declarations, SDK; no obsolete implementation |
| 086.1-F002 | High / security-sensitive duplication | [LocalSession](../../include/ue/instance/LocalSession.hpp) Receive/Matches/Argument/Invoke/Serve, [RemoteSession](../../include/ue/instance/RemoteSession.hpp) analogous paths; [FramedEndpoint](../../include/ue/boundary/FramedEndpoint.hpp) frame send/receive | 086.2 compare complete common invariants and factor only identical wire/contract/transfer logic; retain distinct HMAC/TLS and per-profile admission and lifetime, or document why separation is safer | G01/G02/G03/G04/G05; 16 local/22 remote scenarios, replay/denial/effect and timing; no wire/authority contract change |
| 086.1-F003 | High / duplicated scalar profile checks | [ExternalSession](../../include/ue/process/ExternalSession.hpp) Supports near line 475; [NativePublication](../../include/ue/extension/NativePublication.hpp) Supports near line 482; repeated required scalar shape, exact metadata and declaration counts | 086.2 extract narrowly identical validation if beneficial, retain native ABI vs external wire profile rules, error and authorization differences | G01/G02, native activation/publication/replacement, external session, actual denial and cleanup |
| 086.1-F004 | Medium / build organization | [Root build](../../CMakeLists.txt) 2,695 lines, 138 add_executable, 54 add_custom_target, 70 add_test, 106 ue_enable_warnings call/definition occurrences and 37 IPO-off property occurrences; repeated paired control/sequence/composition targets | 086.3 isolate core/app, test/fixture, benchmark registration and package entry points with narrow helpers for genuinely equal declarations; preserve target names/flags, separate timing/allocation and optional configuration inventories | Full root/SDK/CI and distribution gates; no mode/target or dependency widening |
| 086.1-F005 | Medium / test helper repetition | 48 of 52 test cpp files declare bool Check(bool, std::string_view); ArgumentValidationTests, ProtectedInvocationTests, ResourceTests have identical body | 086.3 share identical small private test helper after comparing all bodies, not assertion counts alone; preserve diagnostics, exit behavior and standalone tests; do not introduce runtime dependency | Every affected test, failure controls, exact CTest names; no weakening |
| 086.1-F006 | Medium / benchmark harness repetition | [Sequence](../../benchmarks/SequenceBenchmarks.cpp) and [Control](../../benchmarks/ControlBenchmarks.cpp) same 128 iterations/seven samples/median, warmup and nonzero balanced allocations; [Composition](../../benchmarks/CompositionBenchmarks.cpp) related but distinct count and allocation oracle | 086.3 share measured infrastructure only when exact workloads/oracles remain distinct and comparable; keep positive instrumentation and separate binaries, no blanket timing abstraction | G05, all affected paired measurements and allocation controls |
| 086.1-F007 | Medium / naming-policy discrepancy | Four installed C ABI headers use PascalCase despite coding standards table specifying snake_case C headers; lexical scan no unprefixed enum-class/concept candidates, struct candidates include native C tags and internal RAII owners | 086.2 fix demonstrably inconsistent internal names only; 086.5 decide retain documented compatibility exception versus approved pre-1.0 header rename; no public include-path change without approval | SDK paths, C/ABI producers and package inventory, compatibility approval |
| 086.1-F008 | High / stability classification | Eight physical detail headers installed by [Install.cmake](../../cmake/Install.cmake); 40 hpp with detail namespace; current examples contain implementation-dependent test oracles | 086.5 classify public stable/experimental/internal by actual interface and transitive include needs; keep necessary implementation headers, use public interfaces in future guides, do not remove files merely for naming | G01, all standalone headers and extracted SDK compatibility, package membership |
| 086.1-F009 | High / assurance gap | CI/Qualification/Sanitizers/Distribution workflows and presets have no dedicated gcov/llvm-cov, static analysis, coverage-guided fuzz or TSan gate; 083 deterministic corpus and sanitizers already applicable | 086.4 establish critical-path coverage, applicable static analysis, bounded fuzz/reproducibility and prolonged lifecycle/concurrency controls; select tools according to actual supported environments, no arbitrary percent or race-freedom claim | G02/G03/G05, malformed/refused effects and lifetime, native exclusions documented |
| 086.1-F010 | High / permanent standalone header evidence | Section 5 new actual 91/91 applicable GCC C++ + 4/4 C11; no standalone-header matrix gate in Qualification.cmake | 086.4 add platform/profile-aware per-header checks with required definitions/dependencies, GCC/Clang/MSVC and C producer applicability | Include autonomy, G01/G04, no universal platform assumption |
| 086.1-F011 | Medium / SDK onboarding and test harness separation | [SDK CMake](../../examples/sdk-consumer/CMakeLists.txt) 326 lines, exact-version/refusal and many independent scenario targets; Main.cpp 86,960 bytes; Threads discovery duplicated at lines 84/170; detail-level test controls | 086.3 remove demonstrably redundant discovery and organize fixtures without changing consumer behavior; 089.2–089.4 deliver a small public-only quickstart separately from qualification harness, tested tutorials and clean SDK journey | G01/G04, independent core import remains dependency-free, exact SDK inventory |
| 086.1-F012 | Medium / documentation organization | README 435 lines, SDK Integration 466, Initial CLI 779, standards 994; historical qualification and current instructions intermixed; old audit pending statements superseded by receipts | 089.1–089.4 reader-oriented restructure, preserve historical evidence, trace all actual APIs and limitations, test links/examples/rendered diagrams and final package | G09, Q-27/29, professional SDK and documentation criteria |
| 086.1-F013 | Medium / measured generic-codec cost | Task 085 documented higher frame codec cost than fixed reference, no attributable controlled regression demonstrated | 086.2 profile if touching framing, keep required validation; avoid optimization only to reduce ratios; 086.4/089 requalify affected paired workloads | G02/G05, exact transport validation, no arbitrary performance budget |
| 086.1-F014 | Low / repository hygiene | 511 regular tracked files; no generated-path or case-fold collision detected; [isolation probe](../../probes/isolation/Main.cpp) prints feasibility outcomes and returns success (diagnostic, not native enforcement gate) | 086.3 review explicit probe role and document diagnostic status; retain evidence, ignore/generated hygiene; do not promote feasibility output to mandatory native protection proof | G04, actual native LPAC/Landlock tests remain mandatory |

F002/F003 are scoped extraction candidates, not permission to change
security behavior or collapse native mechanisms. A correction that
requires material contract, trust, ABI, resource or dependency changes
stops for the required approval. F007 is explicitly a public naming
decision deferred to the freeze gate; use the existing paths until
that decision. F001 requires separate destructive-operation approval.
No current mandatory runtime defect was established by the focused
observations; open high-priority assurance and stability findings
still block V1 until disposition.

## 7. Recommended sequence and closure boundary

```mermaid
flowchart TD
    A["086.1 Pinned inventory and findings"] --> B["086.2 Narrow production sharing and code quality"]
    B --> C["086.3 Build / private test / benchmark organization"]
    C --> D["086.4 Static analysis, coverage, fuzz, lifetime, headers"]
    D --> E["086.5 Public API inventory and approved freeze"]
    D --> F["F001 retain useful 071 test oracles"]
    F --> G["Separate maintainer authorization for stale ref removal"]
    E --> H["087 ABI compatibility"]
```

Prefer small, evidence-led refactor increments with exact before/after
inventory; preserve direct/native core independence and security
boundaries. Before changing build organization capture target,
flags, configuration and CTest inventories; preserve intentional
independent packaging manifest/auditor checks rather than derive all
oracles from one implementation list. Avoid generating an additional
development product. No forced rename, broad folder movement or
framework simply because file counts are large. 086.2/086.3 may iterate
with 086.4 as required by the approved plan. The documentation and
SDK quality work remains 089; no premature public API freeze.

The audit is complete at the approved inventory, machine-assisted
structural/content review and targeted semantic finding scope. This
does not close the findings or substitute for the full static,
coverage, fuzz, prolonged, ABI or installed SDK qualification gates.
No production or test source changes, no new native full matrix,
no new distribution audit, no branch deletion, no version or release
change. Integrate the Markdown findings under the active workflow
and close only 086.1 after exact-main qualification; 086.2 is next.
Parent Task 086 and G06–G10 remain open; 85/90 parent tasks closed.
