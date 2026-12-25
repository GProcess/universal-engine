# CI critical-path optimization

Status: maintainer approved 2026-12-25; first experimental candidate, not qualified.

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
