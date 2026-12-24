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

## Initial candidate observations

Head `887f896b5cc324b1dc0b72e240bf95c5f8b81633` tested merge
`cdcfe72d84c75d917f796d7350a8050b6f42e511`. Coverage job 159586291649:
39/39 selected tests, 106 project files, 39 raw profiles. Lines/branches:
AuthorityGrant 156/156 and 56/58; ProtectedInvocation 123/129 and
32/36; ExecutionWorker 45/51 and 6/6; CompositionDefinition 320/342
and 184/204; Frame 247/277 and 115/142. Coverage data still requires
unexecuted-path review. Fuzz job 159586291715 completed 50,000 runs,
209 coverage features reported as cov, 354 ft, 85 corpus entries,
61 MiB peak reported RSS, no ASan/UBSan failure. Static analysis pending.
Initial Windows installed header checks exposed a real self-inclusion
failure in WindowsToken.hpp (MSVC C7780, C2039, C3861; jobs
159586417835 and 159586494151). Correct Win32-before-SDDL inclusion,
retain the standalone test; no API or implementation logic change.
Reference formatter job 159588305207 supplied exact changes in
CompositionConsumer.cpp and BoundaryFuzz.cpp. Corrected candidate
must be qualified; no transfer of initial run status asserted.

## Targeted assurance follow-up

Initial coverage mapping identifies reachable frame size/identity/UTF-8
and composition budget/association branches. Add deterministic positive
and negative tests for those cases, including unchanged encoder output
on refusal. Add 1,024 completion payload-owner cycles (consumed and
abandoned observers) and 256 captured worker-owner cycles with latch
ordering, checking weak references expire after the final owner is
released. These supplement, not replace, prior sanitizers and lifetime
checks. Actual candidate execution and exact final coverage pending.
No allocator exhaustion, thread-start fault injection, or proof of
absence of leaks/races is claimed. Analyzer review remains fail-closed;
no checker disabled or warning accepted merely by count.

## Exact analyzer diagnostic dispositions (candidate)

Review manifest .github/scripts/analysis_review.json records all 39
previously inspected distinct diagnostics, with exact location, message,
checker, named translation units, occurrence caps, diagnostic source and
translation-unit Git blob IDs, reference Clang version, and individual
rationales. The original 60 warnings remain visible in raw logs and a
machine-readable disposition report. Unknown/changed/excess diagnostics,
nonzero exits and unparsed warnings fail closed. No checkers disabled.
The two modeled leak paths retain exact candidate ASan/LSan and added
lifetime-test requirements; they are not a general leak exclusion. A
paired real leak/release control exercises the analyzer on each run.
Policy tests include wrong path/context, count, source digest, compiler,
checker and nonzero exit. The three applicable Linux standalone source
roles missing from the original CMake compilation database are added
explicitly (SDK Main, isolation probe, both fuzz roles); only two foreign
Windows fixture source files may remain unconfigured in this Linux
profile. Add a separate MSVC /analyze build for Windows native targets and their
fixture dependencies, plus the standalone Windows isolation probe. Preserve
raw build diagnostics and actual compile inventory; unexpected warnings
or command failure block its gate. This is native-path analysis, not a
claim that every possible Windows role was analyzed. Actual results pending.
The compiler/version and matching rules are intentionally conservative;
a future diagnostic source edit or compiler change requires re-review,
not automatic baseline regeneration. No successful review gate asserted
until exact current candidate runs and results are inspected.

## Full assurance candidate observations

Head `c013155c3368f10aa02a82d48be098402d1db3f1`: CI, Sanitizers and
Qualification passed. Coverage and bounded fuzz jobs passed. The original
coverage archive 17787743271 (SHA-256
`4dd77191cbc91342876f9d7b0c8ec1a7a180e1d22c4b6b09d91d71e2613da8bc`)
and analysis archive 17787539387 (SHA-256
`af34aae2869da6012359c248c1f72a6bc7b82636dd5aad7127612de4152e0774`)
were downloaded and independently verified, including ZIP CRC.
Clang: 451 commands, 178 source files, 60 prior reviewed occurrences,
one new diagnostic, no absent reviewed occurrences, two Windows-only
unconfigured files. New diagnostic at Frame.hpp:158:14 originates
from the deliberate moved-from descriptor refusal oracle (trace
analyzer-0244.log); review only that exact source and TU with a cap of
one. No checker suppressed and no test removed. The updated manifest
contains 40 distinct diagnostic entries, 61 prior occurrences.

Windows /analyze initially failed before complete analysis: C4530 in
the standard chrono header, promoted to C2220, because overriding
CMAKE_CXX_FLAGS removed default unwind semantics. Preserve actual
CMake compiler flag defaults by configuring first, then appending
/analyze in a second configure for the native build and probe.
Do not treat this configuration correction as successful analysis.

Coverage remained 39/39 selected tests, 106 project files. Final
observations for this superseded head: AuthorityGrant 156/156 lines,
56/58 branches; ProtectedInvocation 123/129, 32/36; ExecutionWorker
45/51, 6/6; CompositionDefinition 329/342, 191/204; Frame 259/277,
129/142. Remaining reachable cases and exceptional paths require
disposition; no arbitrary threshold or proof of general safety.

## Native Windows analysis follow-up

Head `0156607d97f6fd9516de418298be6b2877ab231e`: all four historical workflows and
Clang analysis, coverage and bounded fuzzing succeeded. Clang job
159608420785 executed 451 commands for 178 files: 61 exact reviewed
occurrences, zero unexpected diagnostics or execution failures, two
foreign Windows fixture exclusions, 11/11 policy tests and reference
positive/negative analyzer controls passed. Native MSVC job 159608421131
reported C6262 in the TLS confidentiality test (16,712-byte stack frame)
and external Windows SDK 10.0.26100.0 ws2tcpip.h:968 C6101 concerning
the vendor function's Mtu output. Move only the fixed 16 KiB test wire
buffer to a scoped heap owner; preserve all bounds, bytes and assertions.
The product TLS implementation and its resource budgets are unchanged.

Use /analyze:WX- for this dedicated analysis build only (Microsoft
/analyze documentation), leaving ordinary compiler /WX unchanged.
Collect all warnings instead of aborting at the first analyzer warning;
review the exact external SDK location, full message, trace, version
and maximum one occurrence, not a global C6101 suppression. This
records an external dependency finding, not proof of the vendor code's
correctness. All other warning codes/locations/messages, excess
occurrences and nonzero build exits remain blocking. Eight policy
tests added. The new candidate must execute the entire Windows scope
and preserve actual diagnostics. Further external occurrences or
project-owned findings require individual disposition.

## Complete Windows analyzer pass — findings candidate

Head `c0015615b535da947bd999d133569c8d6addcb0b`: all four historical workflows passed, as
did Clang analysis, coverage and bounded fuzzing. MSVC job 159624236483
completed the intended native build and probe without the prior TLS
stack warning. It reported 38 warning occurrences before disposition:
two external SDK C6101 diagnostics; project C6262 stack warnings, two
C6011 scalar-output diagnostics, C6001 token diagnostics and C6387
handle/list diagnostics. The exact diagnostic gate correctly failed.

Resolve rather than accept project-owned stack diagnostics. Move the
large test-only coordinator/session objects to scoped heap owners
outside the measured workloads, preserving the existing references and
destruction order. Move the remote test's fixed PEM read buffer similarly.
In native Windows production paths, keep both 16 KiB hash chunk capacities
and the 32,768-wide-character module path capacity unchanged, but use
scoped heap buffers. Prepare retains its existing allocation-exhaustion
handling; Query maps a failed allocation to Symbol/ResourceExhausted
(native code may already have run); LPAC image hashing maps it to
not_enough_memory. No new authorization, path, digest or size rules.
This changes resource behavior: bounded heap allocations replace stack
storage. Actual allocation/paired workload results must be reviewed;
no allocation-free or performance-improvement claim. Explicit scalar,
event, token and attribute-list failure guards preserve test refusals.
Only the second exact vendor SDK warning (*Enabled, same SDK version)
is eligible for bounded review, one occurrence per exact diagnostic;
all project warnings remain blocking. No checker disabled.

## Native Windows analyzer follow-up

Head `62593c30c07a50598edb82d50de695b4a55124ec`, Windows job 159641183652:
the complete analysis build reports no C6262, C6011 or C6387 warnings
from the previously identified sites. Its review finds two external
SDK diagnostics and eleven unexpected occurrences. The latter are
C28182 on the value-initialized nothrow buffer allocations, and two
C6001 diagnostics on the token fixture's handle passed to verification.
Keep all project diagnostics blocking. Use ordinary throwing
make_unique in a narrow try/catch for both new buffers, preserving
the exact same capacities, initialization, lifetime and existing
ResourceExhausted/not_enough_memory results without relying on the
analyzer's nothrow value-initialization model. The ordinary-token
negative control uses the query-only current-process token
pseudo-handle (borrowed, never closed), explicitly confirms the token
is not an AppContainer, and retains the actual refusal oracle.
Real token/handle creation and cleanup remain covered by native
LPAC execution tests. No production authorization change.

Local strict GCC C++23 syntax checks on nine modified consumer
translation units reconstructed from the previously audited SDK
and checked against exact head Git blobs passed 9/9. They are not
Windows-native execution or exact candidate matrix qualification.
The two exact external SDK diagnostics alone were matched by the
revised classifier replay of the original Windows archive
17790562295 (SHA-256
`755741800c6becd8df187851e27527bd12424956046af76a1335d0dc2f311290`);
all 36 original project-warning occurrences remained unexpected.
Ten local policy tests passed. Apply exact reference formatting from
job 159641192729 before requalification; all five formatter blobs
verified, then update the two allocation sites as described above.
Current native and allocation failure results remain pending.

## Native analyzer completion and allocation fault controls

Head `8b8deb9cf536dcc2171962958707f4be20a7221b`, Windows job 159645184091 completed the
native analysis and probe. The 10 policy tests passed and the diagnostic
review reported two exact external SDK warnings and zero unexpected
warnings. The job still failed the clean-source-tree guard. The original
log does not print the dirty paths. Reproduced the Python import cache
locally using the exact two policy scripts; normal invocation creates an
untracked __pycache__ file, while -B does not. Use -B for the analysis
Python entry points and print any remaining dirty paths; preserve the
clean-tree gate. Do not equate analyzer success with the failed job.

The preceding production Windows buffer changes introduced three new
allocation sites. Extend the existing qualification-only allocation
tracker with exact requested-byte failure injection and a failure count,
enabled for the two affected Windows allocation benchmarks. Default
measurement behavior is unchanged. Outside the seven measured paired
samples, check the 16 KiB native loader hashing allocation refusal
(Preparation/ResourceExhausted, no constructor marker), successful
preparation retry, and 32,768 wchar module path allocation refusal
(Symbol/ResourceExhausted, constructor marker, failed session retained).
The LPAC hash fixture injects the 16 KiB allocation failure and then
repeats the existing independent SHA-256 abc vector. No production hook,
budget or authorization change. Native execution is mandatory; the
new controls are not claimed passed until exact candidate qualification.

Additional local GCC 14.2 C++23 installed-SDK probes exercised nine
controlled allocation failures: DescribeFrame 3, CopyFrame 1,
ExecutionWorker::Start 2, TCompletionChannel<int>::Create 2,
CancellationSource::Create 1, all mapped to not_enough_memory and
followed by positive controls. Also exercised protected invocation's
empty native error normalization with successful authorized retry,
and invalidated association refusal at endpoint creation and invocation
without callbacks. Both probes passed ordinary and locally instrumented
ASan/UBSan runs; their 10 and 29 project header dependencies respectively
matched the exact candidate Git blobs. Previously distributed core
library linked, not a fully instrumented new core build. These are
supplemental local branch observations, not a new LLVM coverage report
or native Windows failure result. Actual OS thread launch/Join error
injection remains outside this evidence.

## Scope disposition and final qualification boundary

The approved assurance work is bounded to the current contracts, not
a new architectural round. Retain the permanent tests and actual
qualified configurations. Do not pursue complete branch coverage,
additional analyzers or unrelated performance work to close this gate.

The preceding exact candidate `4308b5816a2e2be3f6bb0cb8756cb44b6d341a25`
passed the complete Windows analysis job 159650131909, including its
clean-source-tree guard and ten policy tests. Its original Windows
analysis artifact 17794305994, SHA-256
`987cca561fa27cb0af52a4b7425fa3d933a3f63c87dbaddaf13a5e6938f0d881`,
was independently verified: two exact external SDK diagnostics, zero
unexpected diagnostics. Its coverage artifact 17792754646, SHA-256
`72ac7df5295d80992fc0c6067269079a3c0c81377366a78c434a154b500757f9`,
and fuzz artifact 17793297378, SHA-256
`d37463c8564a40bc37e2107b44a2f391a15c685585131858da69c159ea0bde84`,
also passed independent ZIP integrity and digest checks. The bounded
fuzzer completed 50,000 runs, with 61 MiB reported peak RSS. These
are observations of that candidate, not transferred workflow status.

### Remaining critical-path coverage limitations

| Critical header | Executed lines | Executed branches | Disposition of remaining paths |
| --- | ---: | ---: | --- |
| AuthorityGrant | 156/156 | 56/58 | Parent operation/requirement mismatch is a defensive check of privately constructed state with immutable exact association. No fabricated or corrupted state used to hit it. |
| ProtectedInvocation | 123/129 | 32/36 | Supplemental installed-SDK probes exercised zero native error normalization, authorized retry and invalidated effect associations before callbacks. The defensive empty-error fallback in the refusal latch is not a separate public operation; supported sequential callers supply a nonzero error or preserve an existing failure. No arbitrary reentrancy claim. |
| ExecutionWorker | 45/51 | 6/6 | Supplemental controlled allocation failures, Linux pthread-create EAGAIN interposition and synchronized self-join exercised exceptional mappings; these are not real system exhaustion, Windows system-error injection or new LLVM coverage. |
| CompositionDefinition | 329/342 | 191/204 | Supplemental installed-SDK controls exercised missing output/identifier/property budgets, incomplete authority declarations, descriptive requirements, valid multi-predecessor joins, exact facet mismatches and invalidated borrowed representation. Sentinel-sized span and invalid internal property/requirement states are defensive limits, not permission to violate borrowing or factory contracts. |
| Frame | 259/277 | 129/142 | Supplemental controls exercised metadata-size refusal, 19 dynamic UTF-8 boundaries and four actual allocation failures in descriptor/copy operations. Repeated identity/creation checks after canonical validation defend against invalid metadata; do not fabricate invalid internal objects. |

Counts above are the actual 39-suite LLVM profile, not combined with
the separate local probes. See the [supplemental control receipt](https://github.com/GProcess/universal-engine/pull/88#issuecomment-8043503926)
and its preceding linked checkpoints for provenance and exact limits.
Unprofiled native confinement continues to require actual enforcement
and sanitizer tests, not coverage-instrumented substitutes. Linux Clang
covers configured portable and applicable Linux roles; Windows MSVC
covers selected native roles, both Windows fixture sources and the
standalone probe, not every Windows compilation database entry.
Reviewed analyzer limitations are not blanket suppression. Existing
sanitizer configurations and synchronized prolonged tests remain
mandatory. ThreadSanitizer is not a qualified gate in this scope;
absence of data races, arbitrary interleavings, resource exhaustion
on every platform and all future malformed inputs are not established.
Do not misrepresent coverage, fuzzing or analyzers as proofs of safety.

### Closure criteria

F001 retains the current API regression oracles; branch deletion
requires separate approval even after successful qualification.
F009 requires the actual analysis, coverage, bounded fuzzing,
negative controls and prolonged lifetime/concurrency results.
F010 requires the existing independent installed SDK per-header matrix
with explicit platform/profile exclusions. F013 retains the existing
paired generic-frame and affected native allocation workload evidence;
no timing-ratio target or unsupported optimization claim. The three
new Windows allocation refusal controls must actually pass.
No additional mandatory product dependency or public include path
change. The four historical required workflows and their protection
names remain unchanged. Quality assurance is an additional explicit
review gate; the historical four-workflow equivalence receipt alone
is not evidence that new assurance jobs executed. This integration
changes qualification inputs and requires the complete exact-main
five-workflow qualification. Do not transfer artifact or run status.

Obtain the final exact candidate's successful full PR checks and
independently verify the five outer and eleven inner distribution
archives. Integrate only with the protected expected-head operation,
then verify main and its full actual qualification and archives.
Record actual receipts before marking 086.4 closed. Parent Task
086/G06 remains open until 086.5; material public contract decisions
and residual branch cleanup remain separate approvals.
