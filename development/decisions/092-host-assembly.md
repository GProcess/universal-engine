# Task 092 — Host Assembly, Configuration and Authority

Maintainer explicitly approved HA-092-01–06 on 2026-12-26.
Baseline main `2195e06accad2fbccb6b7fbe067e1def250f4285`, tree `a6ffcea96f9a629ecc1c0de94dd0c483dd5eef78`.
[Task 091 closure](https://github.com/GProcess/universal-engine/pull/125#issuecomment-8087730560) and
[design proposal](https://github.com/GProcess/universal-engine/pull/125#issuecomment-8087765019).
The [M09 plan](m09-task-plan.md) and [preflight](091-operational-platform-preflight.md) remain binding.

Reviewed [CMakeLists](https://github.com/GProcess/universal-engine/blob/2195e06accad2fbccb6b7fbe067e1def250f4285/CMakeLists.txt), [core targets](https://github.com/GProcess/universal-engine/blob/2195e06accad2fbccb6b7fbe067e1def250f4285/cmake/CoreTargets.cmake), [qualification](https://github.com/GProcess/universal-engine/blob/2195e06accad2fbccb6b7fbe067e1def250f4285/cmake/Qualification.cmake), [execution lifecycle](https://github.com/GProcess/universal-engine/blob/2195e06accad2fbccb6b7fbe067e1def250f4285/include/ue/execution/ExecutionLifecycle.hpp), [authority](https://github.com/GProcess/universal-engine/blob/2195e06accad2fbccb6b7fbe067e1def250f4285/include/ue/authority/AuthorityGrant.hpp), [file acquisition](https://github.com/GProcess/universal-engine/blob/2195e06accad2fbccb6b7fbe067e1def250f4285/src/authority/FileReadAccess.cpp) and existing tests/CI. The core file reader does not establish a regular-file or bounded blocking guarantee; do not silently claim either. ExecutionLifecycle records facts, not host ownership. Current core error codes and public package identity must remain unchanged.

## Approved decisions

- **HA-092-01 — Build and private host boundary.** Private target(s) under the application layer, proposed executable `universal-engine-host`, independent `UE_BUILD_HOST` option default OFF at this stage. No installed public host API, no new mandatory dependency for ue::core or legacy ue_app. CI must explicitly exercise enabled host on Windows/MSVC and Linux/GCC/Clang, debug/release, applicable sanitizer/assurance tests and disabled/without-app/library-only independence; do not remove or weaken current gates. Packaging membership and default distribution selection deferred to 097; any actual CI/dependency changes require full applicable qualification. No version bump in 092.
- **HA-092-02 — Strict JSON parser and dependency provenance.** Propose nlohmann/json 3.12.0, MIT, host-private SAX parser, exact released input (upstream release https://github.com/nlohmann/json/releases/tag/v3.12.0; published single-header SHA-256 aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63). Prefer explicitly provisioned hash-verified input, automated pinned CI acquisition, no implicit network download in a core-only or offline configured build. Preserve license/notice and provenance. Before use verify exact bytes, license, selected tagged API, applicable known defects/advisories and negative controls; decline or return for revision if unsuitable. SAX handler builds typed configuration directly, never a generic DOM or public dependency. Reject raw NUL before parsing (including trailing data after NUL), BOM by profile, invalid UTF-8/escapes, duplicate decoded keys, unknown fields, wrong types, comments, trailing commas, trailing data and unsupported versions. Explicit length-bounded byte input only; no UTF-16/32 input adapter, binary formats or reliance on development-branch features. No raw parser exception text in diagnostics. Upstream documentation https://json.nlohmann.me/api/basic_json/sax_parse/ and https://json.nlohmann.me/features/parsing/untrusted_input/; those evolving docs are not proof for the pinned version.
- **HA-092-03 — Minimal configuration and entry points.** Explicit operator-selected local config or immutable in-memory defaults; no search, environment variable override, include, interpolation, auto activation or persistent mutation. Initial schema 1: object with required integer schema=1; optional limits object with optional integer max_contributions 1–1024, default 64, consumed by the private host's admission/reservation bound (093 must enforce combined catalog counts before publication). No arbitrary extra keys. Initial hard document cap 16 KiB, depth 4 (root=1), 256 SAX events, decoded key cap 64 bytes; reject excess, integer overflow/coercion, fractional/exponent forms for integer fields and invalid text. These are conservative input/profile safety bounds, not universal performance limits. Read at most cap+1 bytes from explicit opened local regular file, verify actual handle and refuse nonregular/unsupported inputs; no path supplied by config. Preserve native path arguments, fail closed on unsupported platform mapping; no adversarial OS namespace or hard I/O deadline claim, no reopening between validation/read. Initial `--help`, `--version`, `check [--config PATH]` (no arguments reports help; check validates and assembles an empty local environment, then cleans up); exact command names, reject duplicates/unknown arguments, no general invocation yet. Simple deterministic success/error and exit status; full machine result schema reserved for 094.
- **HA-092-04 — Ownership and lifecycle.** Noncopyable, address-stable private per-request environment, validated immutable config, stable owners before dependent views, catalog owned registrations not definition ownership, explicit start/stop and reverse-order RAII cleanup; invalid or repeated transitions handled according to private state contract, cleanup safe on partial failure, no background worker or singleton. Reuse lifecycle primitives only where semantics fit; do not confuse work termination with observation/cancellation. Two independently configured environments tested within one process, not claimed to isolate hostile code.
- **HA-092-05 — Policy and authority.** Explicit trusted local operator boundary, default empty effect authority; configuration can restrict limits but never grant access, load code or nominate trust. Reading the explicitly selected configuration is its own host-authorized read, not a grant for later effects. Private host mediation takes exact existing operation/requirement and explicitly approved scope; use controlled grant with zero delegation by default and bounded lifetime, revoke/retire before owner destruction. No general user permission syntax, persistent tokens, arbitrary plugin/process activation or OS elevation in 092. Test-only protected-operation fixture exercises positive grant, denial before callback, wrong operation/requirement, revoked/expired grant, independently counted effects and failure cleanup; no public test bypass. Actual native and external trust policies are detailed in 093/096.
- **HA-092-06 — Verification.** New host tests cover valid/default/malformed/oversized configuration, duplicate escaped keys, NUL/trailing bytes, invalid UTF-8, numeric boundaries, allocation and I/O failure, independent ownership, lifecycle failure/cleanup, effect refusals and actual fixture effect. Test boundary just below/at/above caps, no output of untrusted sensitive text; legacy CLI bytes/behavior and core-only link independence unchanged. Apply required full matrix and independent actual archive audits where applicable, plus host-specific sanitizer, bounded parser fuzz controls and representative allocation/latency/size evidence with OP-091-06 methodology. No weakening of existing qualification; no new publication.

## Dependency preflight evidence

The 953436-byte single-header file retrieved from the upstream v3.12.0
Git tag (blob `82d69f7c5d044c9887c96b90c97f5639083ecd14`) independently
hashes to the approved published SHA-256. The SHA-256 implementation
was checked with the standard `abc` positive control. The tagged
LICENSE.MIT was read, and the tagged iterator-pair SAX overload and
SAX callbacks were reviewed. The [upstream advisory page](https://github.com/nlohmann/json/security/advisories)
reported no published repository advisories at inspection; that is not
proof of absence of vulnerabilities. [Upstream fix 6023](https://github.com/nlohmann/json/pull/6023)
addresses DOM construction and allocation-failure behavior; the
selected custom SAX handler does not construct DOM nodes. Verify
allocation-failure and other boundary controls on the actual compiled
candidate. The release digest is confirmed; no compiled dependency
or native qualification is claimed yet. Direct network access from the
local analysis environment was unavailable; CI provisioning must verify
the actual acquired header again. No dependency added to the core.

## MSVC dependency diagnostic disposition

The exact candidate `da8375b1a58bbf7af5a0e8edb14fc8abe9adc8ff`
completed all five workflows. Qualification and Distribution passed;
all Linux native configurations, formatting, Clang analysis, coverage,
fuzzing, Linux sanitizers and MSVC Release passed. MSVC Debug
([job](https://github.com/GProcess/universal-engine/actions/runs/51921910359/job/160535806888))
and MSVC sanitizer
([job](https://github.com/GProcess/universal-engine/actions/runs/51921910339/job/160536446600))
failed at C2220 caused by C4702 in the verified vendor header
(lines 12607, 12611, 12612, 12614).
MSVC analysis
([job](https://github.com/GProcess/universal-engine/actions/runs/51921910458/job/160534746644))
reported two identical C6294 occurrences at line 12612, in addition to
the two previously reviewed Windows SDK diagnostics.

The pinned
[byte_swap definition](https://github.com/nlohmann/json/blob/v3.12.0/single_include/nlohmann/json.hpp#L12595-L12615)
uses an early constexpr return for one-byte and integral types with
C++23 byteswap, followed by a generic byte loop. The public SAX
dispatch instantiates binary readers although the host passes only
the JSON text format. No binary reader is selected by configuration.
The observed unreachable/empty loop diagnostics refer to that
instantiated vendor path, not host-owned control flow.

Keep the exact approved header bytes, public SAX API, /WX for host
and all other project code and all existing sanitizer/analysis gates.
Use a single MSVC compiler warning disposition (C4702) only while
including that exact hash-verified private header in Configuration.cpp;
restore the warning state immediately afterwards. No target-wide
suppression, no source patch to the dependency, no binary format
enabled. Retain the C6294 analyzer messages in the raw log and accept
at most two occurrences of the exact observed path, line, code and
message in the existing fail-closed review. Added positive/negative
policy tests for exact, excessive, relocated, changed and other
diagnostics. Unknown and project-owned analyzer warnings still fail.
This is a scoped compatibility correction, not a proof of vendor
correctness or a general exception for external diagnostics.

Verify the actual next candidate through full native and assurance
qualification; if the scoped disposition fails, record the real
diagnostic and reassess without weakening project-wide gates.

## Disposition

This record approves implementation within the specified scope. The
separate prospective M10–M15 trajectory is recorded in the roadmap;
it is not a task-plan or publication approval for those milestones.
Task 092 remains open until its applicable full native, assurance,
resource and distribution evidence has been independently reviewed and
protected integration and post-integration qualification complete.
