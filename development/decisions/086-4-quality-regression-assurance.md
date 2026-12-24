# Task 086.4 — Quality and Regression Assurance

Status: initial candidate; no full qualification or finding closure yet.
Exact base `7e8633c8d321abba97956caf5ad7badb363ef9ec`, tree
`384bc6cde437bf390e1fd0cb053e3e2f795c56ba`.
[Approved plan](m08-task-plan.md#approved-v1-quality-amendment),
[findings ledger](086-1-codebase-repository-audit.md),
[086.3 closure](https://github.com/GProcess/universal-engine/pull/87#issuecomment-8040099484).
Retain preceding evidence; do not claim new execution.

## Initial permanent controls

- F010: independent installed SDK header compile-only qualification.
  Explicit 98-header inventory obtained from the complete pinned Git
  tree, compared with actual installed header paths. One generated
  translation unit per applicable header; no PCH, unity build, or
  product source include path. C++23 for C++ and C headers, C11 for
  four C ABI headers. Only the foreign unguarded native loader detail
  header is excluded per OS; three optional TLS headers excluded when
  remote is disabled. Expect 94 nonremote C++ plus three remote C++
  when selected, four C11; 94 C++ and four C11 otherwise. Linux
  native-loader qualification uses the existing Crypto dependency.
  Independent module copied into disposable SDK consumer by SdkTests;
  not a new installed header or package file. Existing extracted SDK
  and ordinary consumer tests remain. Verify actual all-toolchain
  results and diagnose missing self-includes, not blanket exclusions.
- F001: adapt the independently identified useful Task 071 oracles
  to the current installed composition consumer: rvalue span access
  refusal, Interface return type, exact structural budget, equal
  metadata but wrong association, property kind mismatch, authority
  acceptance/refusal and no validation callbacks. Preserve existing
  assertions and current API semantics. No stale implementation
  brought forward. Branch 071 unchanged pending successful controls
  and explicit cleanup approval; verification-only 086.3 ref retained.
- F009: repeat cooperative termination/destruction and composition
  with deterministic existing latches and predicates, 128 cycles,
  without timing correctness thresholds. Add 8192 deterministic
  multi-byte frame mutations (seed 0x6d2b79f5, fixed bounded workload),
  valid payload-only and invalid magic positive/negative controls,
  exact round-trip oracle for accepted frames. Retain all existing
  159488 deterministic protocol mutations and sanitizer controls.
  This is seeded mutation testing, not coverage-guided fuzzing or
  evidence of race freedom or complete path coverage.

## Complementary assurance candidate

The new Quality assurance workflow is additional to the four existing
required workflows; protection settings and existing jobs are unchanged.
It uses the same conservative impact classification. Its Linux Clang 19
static analyzer consumes the actual all-role compilation database and
retains each distinct command, log and unconfigured source inventory.
Warnings or failed commands require disposition; no blanket suppression.
Coverage builds independently with Clang source-based instrumentation,
selects 39 direct native suites by exact CTest inventory and retains raw
profiles, merged data and full line/branch mapping JSON. Native
confinement fixtures are excluded from this profile because profiling
runtime effects are not qualified within their isolation contract;
existing actual enforcement tests remain mandatory. Positive controls
require executed lines and branches in five critical headers, not an
arbitrary coverage quota. The separate libFuzzer target uses four
actual encoded positive seeds, exact accepted round trips and ASan/UBSan.
Bound the run to 50,000 executions or 120 seconds, seed 1831565813,
1024-byte input, 5-second per-input timeout and 1024 MiB RSS limit.
Actual executed count, diagnostics and corpus are pending.
This is the initial Linux scope, not whole-project cross-platform
analysis; inspect unconfigured sources, applicable Windows analysis,
coverage omissions and further resource/lifetime scope before closure.
New CI inputs conservatively require full main qualification, not INT-01
reuse for this integration. No new product dependencies.

## Remaining work

Obtain actual compile and execution results, extend applicable
critical-path static analysis across project-owned code, collect
actual line/branch coverage and map unexercised critical paths,
run bounded coverage-guided fuzzing with documented corpus/seeds and
reproducible limits where applicable, assess prolonged resource,
lifetime and concurrent tests and tool/platform limitations. Do not
adopt arbitrary coverage quotas, claim universal safety, or suppress
findings to pass a gate. Review F013 retained evidence only where
affected. No production contract, mandatory dependency, version,
package membership or protection change intended.

Local repository retrieval is unavailable (DNS failure); exact source
retrieval and checked text transformations are not a native build.
Reference formatter and full candidate qualification pending. All
applicable full PR checks, independent five outer/eleven inner archive
audit, protected integration and exact-main qualification required.
Parent Task 086/G06 remain open. No 086.5 or branch deletion until
applicable gates and specific approvals are satisfied.
