# M08 — Universal Foundation Qualification task plan

Approved by the maintainer on 2026-12-24 before Task 081.
[Complete planning proposal](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031855609) and [approval](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031967682).
Official baseline [v0.6.0](https://github.com/GProcess/universal-engine/releases/tag/v0.6.0) at
`dcd04c23f39d92099d65d033941453fc4ea08e94`; [M07 qualification](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031774644) and
[publication receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032390481).

The [canonical roadmap](../../docs/roadmap.md#113-implementation-tasks)
defines stable Tasks 081–090, scope, deliverables, prerequisites,
execution order and exit-criteria evidence. This plan preserves the
214 approved architectural decisions.

## Approved orientation

Evidence-first qualification and targeted gap closure (option C).
Repeating only existing tests cannot establish coverage of every
indispensable obligation. A general redesign is unjustified without
demonstrated structural defects. Reconcile actual code and evidence
against the [fundamental model](../../docs/fundamental-model.md#11-operational-coverage-for-version-10),
[operational architecture](../../docs/operational-architecture.md#9-operational-coverage-for-version-10)
and [implementation architecture](../../docs/implementation-architecture.md).
Task 081 maps the ten fundamental responsibilities, 40 operational
inventory rows, Q-01–30 and AR-01–10. Add scenarios when mandatory
obligations lack coverage; distinguish stale statuses from missing
implementation or evidence.

```mermaid
flowchart TD
    A["081 Coverage and gaps"] --> B["082 Architecture and minimality"]
    B --> C["083 Security and privacy"]
    C --> D["084 Platform qualification"]
    D --> E["085 Resource and performance"]
    E --> F["086 Codebase and API stabilization"]
    F --> G["087 ABI stabilization"]
    G --> H["088 Distribution and supply chain"]
    H --> I["089 Documentation, SDK experience and RC"]
    I --> J["090 Final qualification"]
    J --> K{"Explicit publication approval"}
    K -->|Approved| L["Official 1.0.0"]
```

Execute in order; independent inventory and test preparation may proceed
after relevant scope approval. No compatibility freeze or release
candidate bypasses dependencies. Maintain a closure ledger; mandatory
gaps must be resolved within the tasks or an explicitly approved plan
amendment. Requalify affected transitive evidence and perform complete
applicable final release qualification. No mandatory guarantee may be
silently deferred.

Q-28 confidentiality and no telemetry: 083. Q-29 multiplatform: 084.
Q-30 resource/performance: 085. All Q-01–30 and additional mandatory
scenarios are reassessed at 089 and 090.

## Scope and separate decisions

No unapproved post-V1 product, broad domain feature suite, universal
protocol, language or scheduler, mandatory dependency, absolute
security or cross-toolchain C++ ABI guarantee. Public contract and
security choices, evidence-backed resource budgets, binary
compatibility envelope, reproducibility conditions and prerelease
technical identity require their applicable detailed decisions.
Distinguish a reproducible build process from byte equality.

Release candidate 1.0.0-rc.1 (and subsequent candidates if justified)
and stable 1.0.0 publication are separate explicit maintainer gates.
This plan does not authorize either publication or advance the product
version. No implementation starts before this planning increment is
integrated under [workflow section 3.1](../WORKFLOW.md#31-milestone-planning-gate).

Initial next task was 081. Tasks 081–085 are now qualified in their
documented representative scopes; [Task 085 closure](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035539190).
The approved quality amendment below governs Tasks 086–090.
Next action after planning-increment integration: 086.1.

## Approved V1 quality amendment

Maintainer [explicit approval](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035435346), 2026-12-24.
The audit of the pinned pre-amendment repository found 509 tracked files,
96 installed headers and a 2,658-line root CMakeLists.txt. Existing
documentation is rich but includes milestone-oriented historical prose
and a long integration example inventory. These observations justify
a deliberate maintainability and developer-experience review, not a
claim that file size or count itself is a defect. The prior 214 approved
architectural decisions, all operational obligations and stable task
identifiers 081–090 remain. No new product domain or speculative
redesign is introduced. Complete Task 085 first; integrate this
planning-only amendment before Task 086.

The following sub-gates are required deliverables within their parent
tasks, not additional numbered milestones. Use evidence-first findings
and scope each correction; batch related changes with traceable diffs.
Record why each material finding is fixed, rejected with evidence or
retained as explicitly nonblocking debt. No mandatory guarantee, known
blocking defect or unsupported required capability may be waived.
Reopen affected G01–G05 evidence when a refactor changes relevant
transitive inputs; retain unaffected qualification with justification.
Each change follows the active protected PR workflow. Material API,
ABI, security, budget, dependency, distribution and version decisions
retain their separate approval requirements.

### 086 — Codebase, Public API and Contract Stabilization

| Sub-gate | Required work | Acceptance evidence |
| --- | --- | --- |
| 086.1 | Whole-codebase and repository audit before changing layout or freezing interfaces | Exact tree inventory including C++23 implementation, headers, native adapters, CMake, scripts, tests, benchmarks, examples and generated/temporary files; assess responsibilities, names, coupling, duplication, unnecessary abstraction, dead code, debt, portability, coding standards and resource/security invariants; stable finding IDs with severity, owner, proposed correction and impacted evidence |
| 086.2 | Justified code and file refactoring | Simplify and modernize where evidence supports it; consolidate meaningful duplication, isolate internals and correct naming/layout and include dependencies; preserve approved semantics, explicit ownership, minimal core and optional separation; document moves/renames and actual compatibility consequences; run affected tests, package checks and performance/security evidence |
| 086.3 | Build, test, benchmark and tooling refactoring | Review root CMake organization, target boundaries, presets, scripts, fixtures and test layout; modularize or remove obsolete material only when justified; preserve supported configurations and packaging; no lowered checks or new mandatory product dependency; verify actual build and test inventories and comparability |
| 086.4 | Quality and regression assurance | Applicable static analysis across project-owned code, critical-path coverage inventory and actual coverage evidence, targeted malformed-input/fuzzing with reproducible seeds and limits, prolonged resource/lifetime and concurrency tests for supported contracts, sanitizer and negative controls; explicitly assess unexercised critical paths, findings and tool/platform limitations; no arbitrary coverage percentage or race-freedom claim; standalone public-header compilation on supported toolchains |
| 086.5 | API and public contract stabilization | Inventory each installed header, target and public interface; stable/experimental/internal classification, semantic identity, errors, ownership/borrowing/lifetime, threading, preconditions, extension points and failure behavior; resolve justified pre-1.0 gaps and obtain material contract approvals before freeze; independent installed compile/link/run positive and refusal cases, source compatibility and evolution policy inputs |

086.1 precedes refactoring; 086.2–086.4 may iterate within approved
scope. 086.5 freezes only after applicable code quality and contract
findings are resolved. No rewrite merely for aesthetics, no forced
folder split, no promise of every static analyzer or universal
allocation-free operation. Future maintenance improvements remain
possible under stable interfaces.

### 087 — ABI and Boundary Compatibility Stabilization

| Sub-gate | Required work | Acceptance evidence |
| --- | --- | --- |
| 087.1 | Binary and wire inventory | Stable versus experimental versioned C ABI, exported functions/types, layout, alignment, calling conventions, ownership, errors, callbacks and lifetime; protocol/schema version and identity inventory; explicit compiler/OS/runtime compatibility envelope |
| 087.2 | Stabilization and compatibility policy | Approved negotiation, refusal, evolution and deprecation/migration rules; correct justified pre-1.0 issues; distinguish C++ source compatibility, C ABI and wire guarantees; no unsupported C++ binary interchangeability |
| 087.3 | Executable independent qualification | Actual independent producers/consumers and module versions in supported environments, compatible positive and incompatible/malformed negative controls, resource/lifetime behavior, affected regression evidence; documented policy ready for SDK reference |

### 088 — Distribution, Supply Chain and Provenance Qualification

| Sub-gate | Required work | Acceptance evidence |
| --- | --- | --- |
| 088.1 | Distribution cleanup and inventory | Intended Runtime/SDK/Complete/library-only membership and optional dependencies; source versus generated assets, package naming/metadata/relocation, licenses; no obsolete or private development data; any membership change receives full distribution qualification |
| 088.2 | Clean installation and compatibility | Independent clean Windows/Linux supported environments, actual extracted runtime and SDK use, install/relocate and compatible consumer build/link/run, required runtime prerequisites and absence/refusal controls; uninstall/upgrade instructions or procedure as applicable, no invented installer |
| 088.3 | Supply chain and security maintenance | Exact dependencies/versions, SBOM, licenses/notices and vulnerability review with evidence-backed dispositions; explicit vulnerability reporting channel and handling policy, dependency update responsibility and known limitations |
| 088.4 | Provenance and reproducibility | Exact source/build/toolchain identity, manifests, hashes and independent archive audits; reproducible process and controlled comparison under documented conditions; distinguish byte equality from repeatable process; assess final documentation membership again in 089/090 |

### 089 — Documentation, Developer Experience and Integrated Release Candidate

| Sub-gate | Required work | Acceptance evidence |
| --- | --- | --- |
| 089.1 | Global documentation audit and refactoring | Reader-oriented English information architecture; reconcile stale milestone prose, duplicates, terminology, references and diagrams against actual code; separate product guidance from development decisions and immutable qualification history; preserve traceability, links and historical evidence, verify packaging and navigation |
| 089.2 | Professional SDK and reference documentation | Windows/Linux installation, minimal CMake program, stable C++ API reference covering all public interfaces, versioned C ABI/protocol reference, error/ownership/lifetime/threading and security semantics, compatibility and migration/deprecation; evaluate generated reference tooling only if justified, not a mandatory engine dependency |
| 089.3 | Guides, tutorials and tested examples | Getting Started, User Guide/CLI, SDK Guide, API/ABI Reference, Extension Guide (creation/loading/activation/replacement), Architecture, Security, Deployment, Performance, Contributing, Troubleshooting; beginner-to-advanced composition scenarios; exact compilable examples and checked links/diagrams; physical organization after actual audit, not a prescribed directory tree |
| 089.4 | Independent developer experience and release readiness | A fresh compatible consumer builds and runs from delivered SDK and its documentation alone without source-tree or undocumented prerequisites; negative cases and troubleshooting, migration notes, changelog/release notes, support/security limits and provenance; final document and package inventory, qualified examples and navigation |
| 089.5 | Integrated release candidate | Approve detailed prerelease identity separately; construct 1.0.0-rc.1 after preceding gates; all applicable Q-01–30, O01–O40, additional mandatory scenarios and quality criteria; full exact candidate/main matrices and independent original archive audits, signed-off findings and candidate receipt; official RC publication requires separate approval |

The exact documentation structure may be adjusted for accessibility
and maintainability. Reference generation is an optional development
tool decision, not an obligation to introduce Doxygen or any particular
generator. Do not retain obsolete examples as current guidance; preserve
their historical evidence separately. Rendering checks require actual
rendered output when claimed.

### 090 — Final 1.0 Qualification and Publication Gate

| Sub-gate | Required work | Acceptance evidence |
| --- | --- | --- |
| 090.1 | Fresh independent cross-cutting review | A distinct review pass against actual candidate, not repetition of old status: assess codebase, architecture, security, privacy, performance, supported platforms, API/ABI, tests, SDK, documentation, distributions and supply chain against all exit criteria and open findings |
| 090.2 | Resolve and requalify | Resolve all blocking findings, evaluate nonblocking limitations/debt explicitly, retest affected transitive evidence; additional RC iterations whenever necessary; no deadline-based waiver |
| 090.3 | Exact final version qualification | Approved version transition, full applicable exact-final remote qualification and independent original archive audits, complete closure ledger, final notes, manifest, support and security policy; verify every mandatory V1 criterion |
| 090.4 | Separate publication gate | Explicit maintainer authorization for exact 1.0.0 revision; verified draft assets, stable tag/release and remote hashes according to workflow; durable final receipt |

### Mandatory V1 acceptance checklist

| Criterion | Owner gates |
| --- | --- |
| Complete operational foundations and traceability | 081, 089.5, 090.1–090.3 |
| Coherent minimal architecture | 082, 086.1–086.3, 090.1 |
| Clean maintainable code | 086.1–086.5, 090.1 |
| Coherent repository organization | 086.1–086.3, 088.1, 090.1 |
| Qualified security and privacy | 083, 086.4, 088.3, 089.5, 090.1–090.3 |
| Qualified performance and resources | 085, affected 086 gates, 089.5, 090.3 |
| Adequate tests and analysis | 086.4, 087.3, 089.5, 090.1–090.3 |
| Stabilized API and ABI | 086.5, 087, 089.2 |
| Independently usable professional SDK | 086.5, 087.3, 088.2, 089.2–089.4 |
| Complete coherent documentation | 089.1–089.4, 090.1 |
| Validated distributions and installation | 088, 089.4–089.5, 090.3 |
| Controlled dependencies and provenance | 088.3–088.4, 090.3 |
| No unresolved blocking defects | All relevant gates, 090.1–090.3 |
| Fully qualified release candidate | 089.5, 090.2 |
| Fully qualified final version | 090.3 and separate 090.4 authorization |

A checklist is an evidence ledger, not proof by assertion. Each
mandatory item must link to the exact applicable evidence, findings
and disposition. These criteria do not guarantee absolute security,
zero bugs, universal platform support or arbitrary numerical SLAs.
The amendment requires no feature-domain expansion, new engine
runtime dependency, public contract change or release by itself.

