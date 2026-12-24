# Task 085 — Resource and Performance Qualification

Status: integrated and qualified in the representative scope; G05 and
Q-30 closed. See final disposition in §7. Baseline main `f05b05e15744b2f71d4dbb0bf7d9e18eff4035e4`,
tree `990113246d017aa910b7b73de99651262243fa51`. Official version remains 0.6.0.
[Task 084 closure](https://github.com/GProcess/universal-engine/pull/82#issuecomment-8034536304),
[approved M08 plan](m08-task-plan.md),
[coverage ledger](081-operational-coverage-audit.md),
[architecture audit](082-architecture-minimality-audit.md) and
[platform qualification](084-platform-qualification.md).

## 1. Scope and evidence-first method

[Implementation architecture §19](../../docs/implementation-architecture.md#19-performance-qualification)
requires reference workloads for native and dynamic invocation,
memory, startup, idle CPU, allocations, communication, storage,
concurrency and isolation. [Workflow §4](../WORKFLOW.md#4-evidence-driven-qualification)
requires equal work and outcomes, separated setup/operation and
timing/allocation measurements, Release without IPO, multiple samples
and positive instrumentation controls. Initial reference values are
not universal budgets. No material new numeric limit, public contract,
runtime dependency, security relaxation or version change is authorized.

The last full actual tested tree is the corrected PR 81 merge
`a04e9d0ce3b602b887afa805e619fe76c12a43fc`, tree
`0ad9481b393560e1419fd33c3f40bf34a37b1dc6`. The
[Task 083 closure](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8034295380)
established exact-tree equivalence; Task 084 changed Markdown only.
The production and benchmark inputs are unchanged at this baseline.
Use the actual successful Release benchmark jobs, not inferred
performance from status alone:
[GCC 159452471082](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452471082),
[Clang 159452470803](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452470803),
[MSVC 159452470822](https://github.com/GProcess/universal-engine/actions/runs/51589830944/job/159452470822).
Exact toolchain and environment scope is in Task 084. These are shared
runner observations, not controlled cross-run or cross-platform speed
comparisons. Earlier M02 process values in
[native foundation qualification](../../docs/native-foundation-qualification.md)
describe version 0.0.1 and different local toolchains, not current
Windows/Ubuntu product measurements.

## 2. Measurement inventory and identified coverage gaps

| Dimension | Existing reference / actual test | Task 085 disposition |
| --- | --- | --- |
| Native invocation | NativeBenchmarks: GetVersion, errors, denied read, native versus protected open/read/close and sequential read | Existing target absent from current remote benchmark gate; restore execution in current matrix |
| Dynamic invocation and representations | Information, representation, conversion, contract, contribution, resolution, invocation, authority and dynamic foundation timing/allocation programs | Allocation coverage current; nine timing targets absent from current benchmark gate; add their execution, preserve all existing assertions |
| Startup | ProcessBenchmarks: actual CLI startup/version and 64 MiB read, 15 samples | Existing target absent from current remote benchmark gate; run on all three current configurations; independent Linux observation below |
| Memory | Object sizes, scoped allocation counts/bytes, native process peak working set/RSS, Windows peak commit | Preserve distinctions; new idle resident and process CPU observations; no inference of whole-system memory from C++ allocations |
| Idle CPU | No permanent runtime by architectural design, no extra thread in initial representative inactive control | Add independent per-scenario native process accounting and observed thread counts for inactive and selected waiting worker |
| Allocations | 44 existing allocation programs and failure injection per toolchain | Actual 132/132 program executions passed at baseline; preserve every existing zero/balance/failure assertion and instrumentation boundary |
| Transport | Scalar/codec, local 47-byte and 32-KiB transfer, local/remote authenticated protected scalar exchanges | Existing paired direct versus UE work, same payload/semantics and native API; retain |
| Storage | Actual five outer artifacts/eleven inner profiles, executable/static library and dependency inspections | Retain audited byte sizes; distinguish compression, installed files, private memory and unbundled dependencies |
| Concurrency | Completion, cancellation, lifecycle, standard jthread versus UE worker, event/message/stream/flow control | Keep phase-specific latency and bounded progress assertions, separate waiting observation from worker lifetime |
| Isolation | Actual platform preparation and protected native execution; same required controls in direct and owned snapshots, mediated reads | Preserve paired work; no comparison against unrestricted execution as equivalent security |
| Recursive/extension overhead | Composition/sequence/control/recursive, points, envelope loading, native activation/publication/replacement, selected deferred/framed/restrictive mechanisms | Existing paired evidence, exact outcomes, explicit allocations and limits; retain |

The current [Qualification.cmake](../../cmake/Qualification.cmake)
executes all 44 allocation programs and many timing paths but not
native, process or the nine listed typed/dynamic timing targets.
This is a demonstrated coverage gap, not an identified production
performance defect. The increment adds only these missing calls
and a development-only [IdleBenchmarks](../../benchmarks/IdleBenchmarks.cpp)
target. All prior benchmark gates remain, no timing threshold or
new CTest requirement is substituted for existing tests. The
qualification-benchmarks preset is Release, IPO OFF and app ON.
Idle is opt-in with UE_BUILD_BENCHMARKS and not part of distribution
membership or runtime linkage.

## 3. Retained actual representative baseline

The three baseline benchmark jobs each report 44/44 allocation
programs, successful invocation allocation failure injection and
Qualification (benchmarks): OK. Tracking uses
[AllocationTracking.cpp](../../benchmarks/AllocationTracking.cpp):
thread-local measuring scope, ordinary new/new[] and delete/delete[],
including sized delete, requested bytes rather than allocator
reservation. It excludes direct C allocation, aligned paths, other
threads, runtime/OS/kernel and OpenSSL internals. A difference between
calling-thread allocations and frees across thread/scope boundaries
is not itself a leak measurement. Retain the executable-specific
oracles; do not assert universal allocation-free execution.

Actual sample medians, reference / UE; each row uses equal-work
comparisons only within the given runner, not between compilers:

| Workload / unit | GCC | Clang | MSVC |
| --- | ---: | ---: | ---: |
| Scalar conversion, 16384 round trips, us | 48.873 / 48.802 | 45.475 / 61.295 | 101.7 / 266.8 |
| Frame codec, 16384 round trips, us | 436.146 / 1246.69 | 361.215 / 2229.22 | 315.7 / 4783.3 |
| Native 32-KiB transfer, 128 operations, MiB/s | 2294.15 / 2312.5 | 2012.57 / 2005.55 | 4379.24 / 4382.6 |
| Native child handoff and frame exchange, us | 926.161 / 937.197 | 1072.87 / 1094.87 | 13730.3 / 13806.9 |
| Native confinement, direct/engine median us | 425.360 / 422.596 | 483.093 / 487.531 | 5030.8 / 5079.8 |

The isolation workloads compare the same required native protections
and fixture on each platform; LPAC and Linux profiles are not the
same isolation mechanism. Reported boundary transport includes the
existing native endpoint and checked progress; no disk/WAN result.

Frame codec and native 32-KiB transfer have zero tracked allocations
in both paths in all three actual runs. Local authenticated interaction
direct 2 allocations / 230 requested bytes; engine 3 / 862; each
has equal matching tracked frees in this workload, all three compilers.
This is a specific owned session cost, not a whole-process allocation
budget. The generic frame codec is slower than the specialized
fixed-schema reference (approximately 2.86x, 6.17x and 15.15x);
absolute engine medians per round trip approximately 76.1, 136.1
and 292.0 ns. Review
[BoundaryWorkload.cpp](../../benchmarks/BoundaryWorkload.cpp):
reference uses a fixed checked prefix and fixed scalar layout;
engine also validates general frame structure, semantic/representation
identity, versions and payload. The comparison exposes real generality
cost; it is not an excuse to omit validation. Previous exact release
benchmark jobs
[GCC](https://github.com/GProcess/universal-engine/actions/runs/51574002835/job/159399487078),
[Clang](https://github.com/GProcess/universal-engine/actions/runs/51574002835/job/159399487008),
[MSVC](https://github.com/GProcess/universal-engine/actions/runs/51574002835/job/159399487060)
reported frame reference/engine batch medians 634.155/1503.18,
287.472/1475.44 and 306.4/4724.8 us respectively. MSVC high relative
cost is already present; GCC and Clang absolute times vary with
runner/reference. Production and workload source unchanged. No
controlled regression demonstrated by comparing separate shared
runner jobs. Preserve the exact frame semantics and allocation
oracle; controlled profiling is needed before claiming an
optimization or an attributable regression. Do not set an arbitrary
universal percentage budget or weaken checks.

## 4. New independent Linux observations

Environment: isolated x86-64 Linux 6.18.64 analysis VM, virtual AMD
EPYC 9V74, five visible logical CPUs, cgroup CPU quota equivalent to
four CPUs, memory limit 4 GiB. Observer and children pinned to one
logical CPU. GCC 14.2.0, -std=c++23 -O3 -Wall -Wextra -Wpedantic
-Werror, no LTO. Shared virtual hardware and scheduling remain;
these observations control workload, executable, affinity, warmup
and output, not exclusive physical CPU or a universal hardware budget.

Original corrected GCC and Clang outer artifacts 17769214310 and
17769982117 were re-used, exact provider SHA-256 checked before
reading the previously audited contents. GCC executable
`0a3680d0fd3d0f2a87a6a82680051cecc8cf2686773f7c0c2610fdb2d3a524f8`,
Clang executable
`e373f2dd3bdf40cc5a25b8b5017f69d42033c8a6d3f52e4154e310fb03c5b37b`,
GCC library
`f7350bdecb4872e35185e60f808b4416efb1fc86d61042fcd2c402c96682ca8b`.
All are actual previously qualified PR artifact bytes (not rebuilt
main distributions). No repeat archive qualification.

### Startup, read and process memory

Exact two executable --version outputs and SHA-256 of their actual
64 MiB stdout verified against synthetic fixture before timing.
Fixture matches PrepareFixture.cmake: repeated 0123456789abcdef
pattern, 67,108,864 bytes. Independent native observer uses
posix_spawn, /dev/null redirection, wait4 with EINTR retry, require
exact zero exit, steady-clock wall time, ru_utime + ru_stime, ru_maxrss
times 1024. Fixed C locale/PATH. One warmup and fifteen measured
runs per compiler/scenario, alternate compiler order per pair,
startup then read per round. This is equivalent Linux process
accounting to the existing ProcessBenchmarks target, with interleaved
compiler order; it is not an execution of that exact source.
Potentially warm page cache and output discarded during timing.
No claim of physical disk throughput.

| Compiler / scenario | Wall ms min / median / max | CPU ms min / median / max | Peak RSS bytes min / median / max |
| --- | --- | --- | --- |
| GCC startup | 1.052454 / 1.194324 / 3.892600 | 1.025 / 1.158 / 3.476 | 1572864 / 1572864 / 1572864 |
| Clang startup | 1.048368 / 1.244298 / 8.168747 | 1.021 / 1.199 / 7.546 | 1572864 / 1572864 / 1572864 |
| GCC read 64 MiB | 13.214010 / 13.651586 / 37.922121 | 13.182 / 13.619 / 37.218 | 1703936 / 1703936 / 1703936 |
| Clang read 64 MiB | 13.143637 / 14.119779 / 17.374566 | 13.109 / 14.080 / 17.085 | 1703936 / 1703936 / 1703936 |

All 60 measured child executions passed. Observed median effective
CLI read rate about 4688 and 4533 MiB/s respectively including
startup, not storage-device benchmark. Maximums show variability
even with affinity. Linux RSS includes shared resident pages;
not equivalent to private commit or allocation counts. No equivalent
new Windows process observation yet; existing target now included
in the required remote matrix.

### Idle CPU and explicit activation

New idle benchmark exact locally compiled pre-format blob
`55842f13f56d22dd0873b4afaf1ae1cbdb6b6572`,
source SHA-256
`a14d055089ebf2a8026da0822845e367261377e8fd3d447a1f2b61e9b2e91db4`.
Compile and link installed GCC headers and exact static library,
-pthread, Release no IPO. Four independent process invocations:
reference_idle (no UE operation), engine_inactive (GetVersion,
default nonjoinable owner), standard_worker (std::jthread) and
engine_worker (ExecutionWorker::Start). Both worker paths execute
the same stop-token wait with semaphore readiness and ten-second
watchdog, then explicitly stop and join. All four share the same
linked harness and native synchronization objects, not a comparison
of two separate product binaries; idle resident overhead includes
the observer/harness. This tests inactive selected primitives and
one explicit waiting worker, not a hypothetical global complete
engine runtime. Setup-to-readiness time is separate from idle
windows; no timing threshold. One 50 ms settling sleep, five
250 ms wait windows. Linux CLOCK_PROCESS_CPUTIME_ID,
current resident pages from /proc/self/statm, /proc/self/task thread
enumeration; Windows uses GetProcessTimes, GetProcessMemoryInfo,
Toolhelp32 snapshot. Observer and runtime accounting are included;
RSS may be approximate. All four CPU observers must detect positive
CPU from a separate 100 ms busy control after the measured phase.
Zero reported Windows CPU may be counter granularity, not zero work.

| Scenario | Setup us (one observation) | CPU ms min / median / max | Resident bytes median | Observed threads |
| --- | ---: | --- | ---: | ---: |
| reference_idle | 0.060 | 0.023345 / 0.024166 / 0.037145 | 1945600 | 1 |
| engine_inactive | 0.211 | 0.035353 / 0.044165 / 0.463206 | 1941504 | 1 |
| standard_worker | 62.752 | 0.034441 / 0.042032 / 0.507152 | 2011136 | 2 |
| engine_worker | 57.315 | 0.037086 / 0.040151 / 0.043194 | 2007040 | 2 |

Raw CPU samples in acquisition order (ms):
reference 0.037145, 0.036142, 0.023345, 0.024166, 0.023795;
inactive 0.035353, 0.056634, 0.463206, 0.038236, 0.044165;
standard 0.045778, 0.038597, 0.042032, 0.034441, 0.507152;
engine 0.037556, 0.040151, 0.041612, 0.043194, 0.037086.
Busy control CPU 99.874547, 99.665159, 99.614649 and 99.703987 ms.
All 20 windows and four positive controls passed, no unexpected
threads, valid worker stop and join, all four exit 0. Final candidate
has bounded worker readiness; earlier development observations are
not substituted for these exact source results. Local reference
clang-format 19.1.7 unavailable; remote formatting is required.
No local MSVC or Clang source compilation claimed.

## 5. Storage and reference protocol

Actual audited Task 083 artifact sizes:
GCC/Clang executables 30,288/24,784 bytes; libraries
16,832/12,360; MSVC executable 45,568 and library 271,014.
GCC runtime/SDK/Complete archive sizes 22,597/430,676/724,538;
Clang 20,728/430,026/734,989; MSVC 33,124/630,036/1,008,130.
Five outer/eleven inner audited profiles, independent SDK import
without OpenSSL/Threads, no new mandatory dependency. Storage
footprint differs from resident memory and requested allocation
volume. SDK optional native/TLS dependencies separately supplied;
no bundled whole-machine storage figure. Recheck actual candidate
distribution, not a promised binary equality.

```mermaid
flowchart TD
    W["Exact selected workload and outcome"] --> R["Direct/native reference"]
    W --> E["UE path with required checks"]
    R --> T["Paired timing, setup separated"]
    E --> T
    R --> A["Separate allocation instrumentation"]
    E --> A
    T --> L["Record environment, samples and variability"]
    A --> L
    L --> D["Investigate attributable regressions"]
    D --> G["Existing acceptance invariants and approved budgets only"]
```

Reproduction: use the exact source/qualified binary identities and
the existing qualification-benchmarks preset; document native
toolchain, configuration, compiler/CRT/library dependencies,
flags, CPU/quota/memory/OS and environment. Same process/fixture
inputs, same protection and output checks, Release with IPO disabled,
warmups and repeated samples (existing programs' actual batch counts),
interleave reference/candidate where the benchmark supports it.
Separate timing and allocation executables; preserve positive
allocation controls and failure injection. For idle, run the four
distinct scenario processes, with the same synchronization and
CPU-observer control. For native process, validate CLI contents
outside timing, separate startup from 64 MiB transfer, report
wall/CPU and peak RSS/commit with native accounting meaning.
For a suspected regression compare same host/toolchain/flags and
repeated paired reference/old/new measurements, inspect actual source
and work, do not infer attributable regression from a noisy cross-run
median. Local controlled evidence is indispensable only for a
specific environment guarantee or unresolved timing finding;
this VM evidence is not an exclusive physical machine result.

Proposed acceptance policy for this scope: retain all existing exact
functional, no-added-worker-before-activation, bounded-work and
allocation assertions, including the new observer controls;
record representative reference ranges and investigate demonstrated
unjustified cost increases. No new fixed milliseconds, MiB,
percentage slowdown or cross-platform bound is inferred from this
data. Any material new performance budget needs an explicit target
workload, environment and evidence-backed requirement plus maintainer
approval. Do not lower existing protections or hide overhead to meet
a budget. Q-30 refers to representative measured resource/performance
qualification, not universal SLAs.

## 6. Pending qualification and G05 disposition

Candidate extends existing benchmark execution, adds development-only
idle measurement, consolidates Task 084 closure. No production code,
public API, dependencies, security policy, package membership or
version change. Existing proof is retained for unchanged inputs;
the new benchmark/build qualification paths require the complete
applicable pre-integration matrix. Verify exact formatter, all
previous gates, newly executed nine typed/dynamic, native, process
and idle timing targets, all scenario counts and positive controls
on the three toolchains, actual sample summaries and new distribution
audit. Assess controlled measurement need and any material budget
decision after those observations; no premature claim of closure.
Apply full post-main qualification if integration equivalence is
ineligible for these build-input changes. Record the exact gate.

G05/Q-30 and Task 085 remain open; do not start Task 086 until
applicable evidence and integration closure. G06–G10 and full
integrated candidate/final acceptance remain mandatory.

## 7. Integrated qualification and final disposition

The preceding candidate evidence and limitations are retained. The
[complete pre-integration receipt](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035503139)
and [integration closure](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035539190)
supersede all pending gate statements. Exact main `68abd5d84fd75ecbe8afd8bd505fff6a79bf5465`, tree
`5c65a7427b1ba4ef591f755cad95ed0df7860e79`; 27/27 full PR jobs, five outer/eleven inner audits,
four exact-main INT-01 proofs passed. All 132 allocation program
executions, 36 added timing target executions, 90 remote process
observations, 60 remote idle windows and 12 positive CPU controls
passed. Actual native Windows CLI median startup/read-64-MiB wall
4.574400/47.406100 ms, peak working set 4526080/4644864 bytes;
idle median CPU counter 0 ms in the four scenarios, one inactive
observation 15.625 ms, thread counts 4/4/5/5 relative to observed
baseline. Counter granularity is not zero CPU. No universal SLA,
new numerical budget or attributable regression asserted. G05 and
representative Q-30 are closed, subject to reassessment of affected
inputs and final 1.0 acceptance. [Approved quality amendment](m08-task-plan.md#approved-v1-quality-amendment)
requires qualified codebase consolidation before API freeze; preserve
all existing performance and protection invariants.
