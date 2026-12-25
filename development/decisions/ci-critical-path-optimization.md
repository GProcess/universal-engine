# CI critical-path optimization

Status: maintainer approved 2026-12-25; four native scheduling increments qualified; conservative documentation impact increment pending.

[Existing OPT-01–12 plan](../workflow-optimization.md) · [Task 089 layout](089-1-documentation-layout.md) · [PR 97 evidence](https://github.com/GProcess/universal-engine/pull/97#issuecomment-8050036711)

## Measured baseline

PR 97 corrected candidate 367a59792d79896bd40bc62cdbc2a4c3cbdd1d2d,
tested merge c6bebeb3fcda0df20b4a5b88829115b60f029a96.
Provider job start/end timestamps, not controlled hardware benchmarks.

| Slowest job per workflow | Seconds |
| --- | ---: |
| Clang static analysis | 1107 |
| Distribution Windows MSVC | 1038 |
| Qualification MSVC options | 644 |
| CI MSVC Release | 408 |
| Sanitizers Clang | 334 |

Clang analyzer step alone: 1048 seconds, 451 distinct commands across
178 configured files, two platform-excluded files, 61 reviewed occurrences,
zero unexpected diagnostics. Source roles use two worker threads. Windows
distribution builds/tests one Release tree and qualifies SDK and Complete
consumers sequentially; its normal artifact profiles must retain byte parity.

## Approved scope and staged implementation

Target: experiment toward 5–8 minute critical path without reducing coverage.
No promise of that elapsed time or lower runner consumption. No native product,
dependency, version, publication or branch-protection change.

First candidate: split Clang command inventory across four independent runners.
Use deterministic greedy source-group partition (all command roles of each source
stay together, preserving existing per-source occurrence limits). Two existing
threads per worker; preserve exact commands, reference controls, compiler
identity, warning policy, raw evidence, timeout and platform exclusion checks.
Each worker computes the entire plan and reports its digest, counts and checkout.
The original named Clang static analysis job becomes a fail-closed aggregate,
checking current-attempt provider job and log receipts, exact revision and
matching full command plan/compiler/counts. Missing/failed/duplicate/mismatched
receipts fail. No shared caches, new external action or disabled checker.

Correct a pre-existing omission: Quality assurance was not part of the automatic
four-workflow baseline and exact-tree proof checks, despite being manually
verified. Require all five workflows and the new 36-job full inventory; maintain
the five original distribution artifact IDs/eleven archives. Old four-workflow
proofs do not satisfy the new policy. Existing required job names unchanged.

Next separate experiment: parallelize independent extracted-profile qualification
while retaining a single original build per toolchain, exact archive/sidecar
inventory and shared binary parity. Assess resource contention versus isolated
runner handoff. Do not waive SDK or Complete consumer execution, reuse cross-run
build outputs, or change benchmark timing methodology. Subsequent experiment:
conservative documentation impact classification and measured cache efficiency.

Require full pre/post qualification and original-byte archive audits for CI
policy changes. Record actual partition coverage, warning equivalence, job
times, longest workflow path, queue time and aggregate runner duration against
the baseline; if no benefit or coverage gap, correct the experiment before
adopting it. Task 089.1 main qualification remains a dependency.

## First candidate observed result and second experiment

[PR 98 pre-integration qualification](https://github.com/GProcess/universal-engine/pull/98#issuecomment-8050486665):
451 commands, 178 files, 61 reviewed occurrences, zero unexpected diagnostics.
Four workers plus the aggregate took 430 seconds elapsed, versus 1107 seconds
in the original job (61.2% observed reduction); summed worker duration 1183 s
versus 1107 s (+6.9%). Main qualification at 7aff2bea17c163281c86ae43474bc5e0b465fc3b
is pending at the next candidate's preparation. These are shared-runner observations.

Windows normal distribution now has an experimental same-run staged producer
and three independent installed/SDK/Complete consumer workers. Preserve full
CTest inventory and run every native test except the explicitly deferred installed
SDK role on the single original Release producer. The producer's staging target
retains original packaging inventories, archive extraction, content checks and
Runtime/Complete CLI execution, but does not publish or claim qualified output.
It independently installs the original SDK using the existing components and
requires its bytes to match the SDK profile. Transfer only original distribution
ZIPs, sidecars and installed SDK bytes plus an exact source/run/attempt manifest,
never producer CMake caches or a cross-run object cache. Provider artifact ID and
SHA-256, safe ZIP handling, exact member hashes and metadata are checked by every
consumer and the original named aggregate. Each consumer verifies hosted image,
MSVC toolset/SDK/environment identity, selected compiler/build-tool hashes and
OpenSSL development/runtime hashes, then builds and executes the original full
SDK suite in its separate worktree. The installed role retains relocation.
No claim of bit-identical runner systems; each worker supplies fresh execution.
The aggregate requires every role's successful provider job and exact receipt,
and only then republishes the three original archive bytes and sidecars under
the existing qualified artifact name. Five final provider artifacts and eleven
independent inner archives remain mandatory. Local/default and Linux package
paths and library-only packaging retain their original synchronous behavior.
Missing, corrupt, duplicate, wrong-role, wrong-run or mismatched toolchain
inputs fail; no fallback to skipping consumer validation. Full PR/main matrix
now has 40 jobs. No change to public release, protected status names or paid
runner tier. Measure actual end-to-end span and summed runner time before
claiming benefit. Existing 10m44s MSVC options path remains a separate target.

## Second measured result and third experiment

[PR 98 main closure](https://github.com/GProcess/universal-engine/pull/98#issuecomment-8059088455):
36/36 jobs, 11/11 new archives. Clang 441 seconds on main; the original Windows
distribution took 1059 seconds. [PR 99 pre-integration evidence](https://github.com/GProcess/universal-engine/pull/99#issuecomment-8059108800):
40/40 jobs, 11/11 final archives and independent original stage audit. All
three SDK consumers qualified the identical producer bytes. Windows distribution
elapsed 573 seconds (-45.9%); summed job durations 1031 seconds (-2.6%).
Shared-runner observations, not billed-time or controlled-hardware comparisons.
Main qualification of the second candidate remains required.

Next observed bottlenecks: MSVC options 850 seconds (without-app 539.910 s,
library-only 5.525 s, extracted library-only SDK roughly 266 s);
MSVC benchmark worker 593 seconds, with roughly 498 seconds of initial
compilation and 59 seconds of benchmark execution. PR 98 main MSVC benchmark
worker 772 seconds. GCC options 545 seconds. Linux Clang distribution 726 seconds.
No cross-phase MSVC cache hit observed; GCC had four such hits. Separate
MSVC/GCC without-app and library-only workers, retaining exact configured tests,
library-only package, applicable without-tests/mixed ABI checks, existing
fresh same-job cache controls and unchanged named aggregate gates. Measure any
lost cache benefit against elapsed time; no shared/restored cache.

For MSVC only, independently configure three benchmark workers with the existing
preset. Partition the actual Ninja all phony input inventory into nonbenchmark
native outputs, allocation outputs and timing outputs. All original default
targets must compile across the three workers, with all dependencies built
normally. All original execution commands are declared once in the existing
CMake gate. Allocation/failure-control operations and timing operations execute
in original relative order in their own independent runners; the native role
retains complete native default-build compilation coverage and executes no
benchmark workloads. No parallel timing workloads within a runner, no benchmark
threshold, no change to benchmark code, no omitted target, no build-cache transfer.
Each role still validates complete CTest inventory and required configuration.
The provider proof checks all three successful exact-revision receipts, matching
toolchain identity and full target/operation plan hashes, and exact partition
counts. Unknown, incomplete, duplicate, inconsistent or failed evidence blocks
the original three named qualification gates. Full matrix: 45 jobs. Linux
benchmark and Clang options paths unchanged. Require real provider measurements
and full pre/post independent archive audit before adopting. No public release,
protection or paid runner tier change. Linux distribution optimization remains
a separate subsequent experiment.

## Linux distribution experiment

[PR99 main closure](https://github.com/GProcess/universal-engine/pull/99#issuecomment-8062568189)
confirms Windows 538s versus 1059s. [PR100 pre-integration proof](https://github.com/GProcess/universal-engine/pull/100#issuecomment-8062991938)
qualified 45 jobs and 305 physical benchmark outputs, 47 allocation and 48 timing
operations. Main100 qualification remains pending. Linux distribution now limits
elapsed time (GCC 598s on PR100, Clang 426s; earlier Clang 726s). Apply the same
single-producer, three-consumer, original-byte aggregate protocol separately to
GCC and Clang, preserving all native isolation provisioning and SDK tests.
Keep TAR bytes and sidecars unchanged, check regular member permissions (0644
for data, 0755 for the application), reject unsafe/special members and preserve
modes on controlled extraction. Require same-run compiler-specific provider
identity, manifest, toolchain and OpenSSL fingerprints, and all three receipts.
Windows transport and local/library-only behavior remain intact. Full 53-job
matrix; independently audit five final artifacts and eleven inner archives plus
all three stage archives. Measure actual elapsed and cumulative runner times.
No protected status names, public API, paid runner tier or release change.

## Qualified native scheduling and bounded historical context experiment

[PR100 main closure](https://github.com/GProcess/universal-engine/pull/100#issuecomment-8063273356)
and [PR101 main closure](https://github.com/GProcess/universal-engine/pull/101#issuecomment-8063608580)
establish the complete current 53-job matrix and independent final/stage
archive audits. Main101 GCC/Clang distribution spans 348/368 seconds versus
422/734 seconds on main100; Windows 593 seconds versus original 1059 seconds.
Main101 observed end-to-end span 605 seconds, candidate101 599 seconds.
The sum of main101 job durations is 9646 seconds, not billed runner minutes.
The 5–8 minute full qualification target has not been reached consistently.
Further splitting can increase total compilation and transfer overhead;
preserve the current full native matrix while evaluating impact-based savings.

Task 089.1 needs historical/current status distinctions in old milestone
records. Permit only a bounded, plain-prose historical context block after
the H1 of the seven explicitly listed existing qualification records, ending
with the fixed link to the already installed roadmap. The original record
must remain byte-identical after stripping that block from old/new versions.
No modified measurement, heading, diagram, reference, example, contract,
package membership, source, policy or configuration can use this additional
lightweight case. Adding or removing a historical record or removing its
annotation is full. Existing strict link/fence/whitespace/mode and successful
preceding-main requirements apply; reject duplicate/nonregular installed
Markdown. The new annotation is reviewable context, not new qualification
evidence; do not infer semantic accuracy automatically. The previously
audited SDK and Complete profiles already contain the seven records and
roadmap; Runtime does not. Do not claim new archive bytes on a lightweight
change. Full qualification and independent archive audit of this classifier
change itself are mandatory, followed by a real eligible historical-context
increment in Task 089.1 and actual PR/main skip evidence before declaring
the additional path qualified. Keep all technical documentation changes
and executable examples subject to existing full qualification. No generic
Markdown waiver, public API, package layout, cache or protection change.

## Classifier qualification and real documentation candidate

[PR102 exact-main closure](https://github.com/GProcess/universal-engine/pull/102#issuecomment-8064161467)
confirms 53/53 jobs, 102 controls per impact workflow and independently
audited eleven final archives and three stages. Full PR/main elapsed spans
474/505 seconds respectively; target attained on the PR, not consistently.
Main102 sum of job durations 9121 seconds, not billed runner minutes.
The classifier change did not reduce that full native matrix. The following
Task 089.1 increment exercises the actual lightweight path by adding only
the seven bounded context notes and these development records. Require real
PR and main classification, preserved named status inventory and verified
absence of native allocations or new distributions before closure. Keep the
full matrix for all technical contract, source, example and policy changes.

## Measured historical-context result

[PR 103 and main](https://github.com/GProcess/universal-engine/pull/103#issuecomment-8064359673)
qualified the bounded annotation path. First impact start to last job
completion took 11 s on the PR and 10 s on main. Summed allocated job
durations were 44 s and 41 s respectively. Each phase ran five impact
jobs and skipped 26 conditional jobs including all eight protected names.
Neither produced distributions. The receipt records the attempt-specific
evidence and raw log limitation. Retain the PR 102 main native baseline.
This closes the experiment for the approved scope. These observations
do not establish a faster full matrix or a guaranteed elapsed time.

## Technical Markdown impact experiment — maintainer request, 2026-12-25

The maintainer explicitly requested removal of unnecessary full native
qualification for documentation-only changes. PR 108 changes only
existing SDK/ABI reference prose, tables and navigation plus development
Markdown, yet the existing classifier selects the complete 53-job matrix.
Do not cancel or reinterpret that already running qualification.

Extend the existing documentation path to modifications of regular
product Markdown, preserving raw non-Mermaid fenced blocks, exact
historical annotation rules, package membership and successful prior
main evidence. Validate links within each affected installed profile
against the two canonical CMake lists, retaining existing repository
link, fence, whitespace and duplicate checks. The SDK guide is an
executable test input since PR 107; compare its exact selected snippets
and refuse ambiguous or changed selectors. Bind this eligibility to
the reviewed SdkTests.cmake Git blob. Unknown consumers, examples,
new/deleted/renamed documents, nonregular modes, source or policy
changes and any uncertain membership retain the full path. Mermaid
and prose semantic/visual review remain independently required.
No native/ABI contract, package layout, required status name, workflow
matrix or release policy changes. New archive bytes are not qualified
by this path; the next actual distribution or release qualification
must include the updated documentation.

The classifier change itself requires the full current PR matrix,
independent original-byte archive audit and actual main integration
qualification. Follow with a real eligible technical documentation
candidate and measure both PR/main job inventories, elapsed span and
retained evidence before declaring this optimization qualified. Expected
eligible path: five impact jobs, 26 conditional skips and no native
build or distribution generation. These are policy expectations,
not measured results.

### Focused development evidence

[PR 108 integration](https://github.com/GProcess/universal-engine/pull/108#issuecomment-8066877375)
qualified the previous reference increment. The policy files were
prepared independently at dc27ce0dc467c71026cc69c7c455e4a8868c0c53;
all five baseline policy paths are unchanged on integrated
fdcad116eefe369522ab963305c2d8203977b1e8. Preserve the prepared branch.

Reconstructed the exact candidate impact.py, test_impact.py and
markdown_links.py in an isolated Python environment and verified
their Git blob IDs against the repository. All 47 impact tests
passed (31 retained, 16 new; observed 4.585 seconds). The
reuse_qualification import was an inert stub; no provider reuse
or hosted workflow qualification is claimed by this isolated test.

Retrospective product-document replay used the two actual hash-verified
PR 107/108 Complete archives and original SDK membership; 70 Complete
and 68 SDK Markdown paths. The actual literal CMake installation and
package SDK lists matched. Reconstructed just those lists in a disposable
Git repository with original documents, supplied the actual reviewed
SDK test blob identity from the pinned repository, and ran the exact
candidate classifier. The PR 108 technical-document delta classified
documentation; all six non-Mermaid SDK guide fences and the two extracted
snippets are unchanged, ABI guide has no non-Mermaid fence. Changed
SDK selector classified full. This is a retrospective focused control,
not a hosted PR or complete source-tree replay. Full policy qualification
and a real eligible PR/main experiment remain outstanding.

## Measured technical Markdown optimization closure

[PR 109 full main qualification](https://github.com/GProcess/universal-engine/pull/109#issuecomment-8067409555)
establishes the new policy baseline, 53/53 jobs and independent audits
of eleven profiles and three stages. [PR 110 PR qualification](https://github.com/GProcess/universal-engine/pull/110#issuecomment-8067470260)
and [main closure](https://github.com/GProcess/universal-engine/pull/110#issuecomment-8067495752)
demonstrate the actual lightweight path on ten existing technical
guides and three development records, with 46 preserved raw fences.

| Observed phase | Executed jobs | Elapsed seconds | Sum of allocated job durations (seconds) |
| --- | ---: | ---: | ---: |
| PR 108 full technical documentation | 53 | 608 | 9390 |
| PR 110 technical Markdown | 5 | 16 | 53 |
| PR 110 integrated main | 5 | 13 | 51 |

Elapsed span uses the first allocated job start to last completed job;
it excludes initial queue time. Both lightweight phases retained 26
skipped conditional records, all eight required names, five successful
impact jobs and no new artifacts. The previous native proof remains
applicable, not a new binary execution or archive qualification.
The 97.37% observed PR span reduction is not a guaranteed timing,
controlled hardware benchmark or billed-minute claim. The approved
technical Markdown experiment is closed. Retain the full policy for
ineligible changes, and perform exact new distributions for a release.
No further CI experiment is implied by this closure.
