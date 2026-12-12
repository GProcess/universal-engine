# Evidence by revision

## Integration

An independent inspection on 12 December 2026 matched each merged PR, push run, job checkout
and named CTest results. [Offline job ledger](ci.json) records the integrated SHA per run.
Each job inherits that SHA, used the matching Ninja preset with AUTO, and passed every test in
the ordered list. The `times` vector uses this same order. Times and real elapsed `seconds`
are displayed to hundredths of a second. Zeros reflect rounding. Never sum them to estimate
elapsed time or use them as product latency. The seven runs comprise 28 jobs and 280 passing
executions including repeats. No documentation job existed then.

| Task | Integration | Push run | Successful jobs in Ubuntu Debug, Ubuntu Release, Windows Debug, Windows Release order |
| --- | --- | --- | --- |
| 007 | [#2](https://github.com/GProcess/universal-engine/pull/2) | [#7](https://github.com/GProcess/universal-engine/actions/runs/48889190756) | [150350963432](https://github.com/GProcess/universal-engine/actions/runs/48889190756/job/150350963432) · [150350963462](https://github.com/GProcess/universal-engine/actions/runs/48889190756/job/150350963462) · [150350962927](https://github.com/GProcess/universal-engine/actions/runs/48889190756/job/150350962927) · [150350963493](https://github.com/GProcess/universal-engine/actions/runs/48889190756/job/150350963493) |
| 007.1 | [#3](https://github.com/GProcess/universal-engine/pull/3) | [#11](https://github.com/GProcess/universal-engine/actions/runs/48963050636) | [150596463074](https://github.com/GProcess/universal-engine/actions/runs/48963050636/job/150596463074) · [150596462813](https://github.com/GProcess/universal-engine/actions/runs/48963050636/job/150596462813) · [150596462601](https://github.com/GProcess/universal-engine/actions/runs/48963050636/job/150596462601) · [150596462829](https://github.com/GProcess/universal-engine/actions/runs/48963050636/job/150596462829) |
| 008 | [#4](https://github.com/GProcess/universal-engine/pull/4) | [#15](https://github.com/GProcess/universal-engine/actions/runs/48970969035) | [150621462186](https://github.com/GProcess/universal-engine/actions/runs/48970969035/job/150621462186) · [150621462141](https://github.com/GProcess/universal-engine/actions/runs/48970969035/job/150621462141) · [150621461956](https://github.com/GProcess/universal-engine/actions/runs/48970969035/job/150621461956) · [150621462166](https://github.com/GProcess/universal-engine/actions/runs/48970969035/job/150621462166) |
| 009 | [#5](https://github.com/GProcess/universal-engine/pull/5) | [#18](https://github.com/GProcess/universal-engine/actions/runs/48975685631) | [150636492013](https://github.com/GProcess/universal-engine/actions/runs/48975685631/job/150636492013) · [150636492328](https://github.com/GProcess/universal-engine/actions/runs/48975685631/job/150636492328) · [150636492280](https://github.com/GProcess/universal-engine/actions/runs/48975685631/job/150636492280) · [150636492300](https://github.com/GProcess/universal-engine/actions/runs/48975685631/job/150636492300) |
| 010 | [#6](https://github.com/GProcess/universal-engine/pull/6) | [#21](https://github.com/GProcess/universal-engine/actions/runs/48982510119) | [150658422026](https://github.com/GProcess/universal-engine/actions/runs/48982510119/job/150658422026) · [150658422339](https://github.com/GProcess/universal-engine/actions/runs/48982510119/job/150658422339) · [150658422306](https://github.com/GProcess/universal-engine/actions/runs/48982510119/job/150658422306) · [150658422227](https://github.com/GProcess/universal-engine/actions/runs/48982510119/job/150658422227) |
| 011 | [#7](https://github.com/GProcess/universal-engine/pull/7) | [#24](https://github.com/GProcess/universal-engine/actions/runs/48989802749) | [150681490581](https://github.com/GProcess/universal-engine/actions/runs/48989802749/job/150681490581) · [150681490554](https://github.com/GProcess/universal-engine/actions/runs/48989802749/job/150681490554) · [150681490274](https://github.com/GProcess/universal-engine/actions/runs/48989802749/job/150681490274) · [150681490622](https://github.com/GProcess/universal-engine/actions/runs/48989802749/job/150681490622) |
| 012 | [#8](https://github.com/GProcess/universal-engine/pull/8) | [#28](https://github.com/GProcess/universal-engine/actions/runs/49001838019) | [150720180142](https://github.com/GProcess/universal-engine/actions/runs/49001838019/job/150720180142) · [150720180340](https://github.com/GProcess/universal-engine/actions/runs/49001838019/job/150720180340) · [150720180355](https://github.com/GProcess/universal-engine/actions/runs/49001838019/job/150720180355) · [150720180483](https://github.com/GProcess/universal-engine/actions/runs/49001838019/job/150720180483) |

Reproduce at the indicated revision with `cmake --preset debug`, `cmake --build --preset debug`
and `ctest --preset debug`, then repeat with `release`. These are historical results from hosted
runners. Exact images, hardware, flags beyond presets and power settings are unknown here.
Feature heads, local trees and synthetic PR merges are excluded from these totals.

[Task 012.1 checks](local.md) describe the separate documentation working tree.

## Local history

Contemporary task reports for engine 0.0.1 supply the observations below. Use the same
[build steps](../guides/start.md) and `ctest --preset debug -V -R '^error'` or the suite
patterns below to inspect current behavior. Commands here are reproduction paths. Exact
original command lines, measured tree hashes, machine specifications, load, power and
additional flags are unknown unless specifically recorded. Local means Windows x64 MSVC 19.51
and Fedora WSL x64 GCC 16.2.1, Debug and Release, subject to the narrower scopes below.
[Sizes in bytes](sizes.csv) are object layouts per build, including inline storage, excluding
heap payloads. Treat each layout as one observation. They establish no ABI guarantee.

## Task 008

After controlled allocation failure exposed a partially overwritten assignment destination,
copy before replacement preserved both errors and allowed retry.
[check_failed_copy_assignment](../../tests/error_allocation_test.cpp) tests the strong
guarantee. The probe observes ordinary scalar new on the current thread only. The combined
Result size row applies separately to void, int and unique_ptr of int.
[check_names](../../tests/error_test.cpp) tests current names. Inspection of
[src/error.cpp](../../src/error.cpp) at PRs #4, #7 and #8 confirmed nine, then ten
(including invalid_state), then twelve (adding not_found and ambiguous).

## Task 009

The simulated [check_all_masks](../../tests/system_provider_test.cpp) expects and reported
one complete report, 30 partial and one original OS failure per configuration.
`check_repeated_reads` accepts absent model, version and core count, then fails the CPU
section on a simulated retrieval error. `check_invalid_measurements` rejects out-of-range
values even when a provider skips validation. Use `-R system_provider`.
Clock bounds permit zero elapsed time. No acquisition or authorization was tested here.

## Task 010

Windows build 26300 and Fedora 44 WSL ran real reads. [Release samples](native.csv) use
one steady-clock aggregate observation per host in microseconds. Use `-R system_native`.
[Integration](../../tests/native_system/integration.cpp) requires five valid successes
and a complete report. [Windows helpers](../../tests/native_system/windows.cpp) cover
encoding, architecture inputs, groups and sizing. [Linux helpers](../../tests/native_system/linux.cpp)
exercise sparse topology, inconsistent inputs, file errors, precedence and budgets.
Synthetic cases are platform-specific. Actual emulation, wider hardware, suspend transitions
and deterministic Windows uptime API fallback remain unverified.

## Task 011

Reported 80/80 executions across both hosts in Debug and Release AUTO and Debug OFF,
plus 60 concurrency repetitions. Use `-R runtime_`. [Controlled time](../../tests/runtime/deadline.cpp)
exercises shared expiry and rollback. [Allocation failure](../../tests/runtime/allocation.cpp)
preserves retained detail through a failed diagnostic copy and retry.
At PR #8, [optional_failure](../../tests/runtime/lifecycle.cpp) checks degraded startup,
accepted stop, successful finish and retained diagnostics. The
[shutdown requirements](../architecture/runtime.md#component-obligations-and-failure-order)
preserve external resources. These resolve earlier review questions at this revision.
Noncooperative components can still block indefinitely.

## Task 012

Use `-R registry_`. The initial local report on an unstaged tree based on PR #7 recorded
21, 21 and 18 passes per host in Debug AUTO, Release AUTO and Debug OFF. Ten extra runs
each of registry_concurrency and registry_stop per host exercised scheduling. The corrected
review report associated with feature head `5af0459472e06d5a1406156955f99ffeceaaf14e`
also records 120/120 plus 40 focused repetitions. Keep the reports separate. Overlap and
exact measured trees cannot be reconstructed. The original review visually inspected both
registry diagrams on GitHub. Corrections left their sources unchanged.

### R1

[Shared activation](../design/DD005.md#dd005-h1) needed consistent failure filtering.
[contenders and restricted_waiters](../../tests/registry/concurrency.cpp) check one factory,
no reads on failure, stripped text and native detail, `unsupported` for entitled participants,
`unavailable` for filtered and late callers and `permission_denied` after member revocation.
`revoke` checks that a different authorized caller still succeeds. The
[system test](../../tests/registry/system.cpp) checks hidden membership, zero work on
denial and sanitized nested and outer errors. No atomic external revocation is established.

### R2

An earlier ordinary error could obscure the quarantine cause.
[quarantine_after_failure](../../tests/registry/lifecycle.cpp) retains `unsupported`,
independent `internal_error` quarantine and cleanup `timeout` through shutdown.
[Reverse cleanup](../../tests/registry/stop.cpp) checks actual publication order,
one deadline and one destruction. Size changes are in the initial and review rows.

### R3

A throwing final transfer or fallible projection could undermine committed results.
[Compile-time assertions](../../tests/registry/composition.cpp) exclude both contract shapes.
The resolution case separately tests uniform denial with or without a hidden sibling,
ambiguity even with a disabled or failed sibling and exact selection. These controlled
policies provide no production security qualification.

### Initial run durations

The initial verification report recorded these durations in seconds. Each row represents
the first CTest run for that build. Elapsed includes configure, build and that run.
Windows built incrementally. Fedora used a fresh native copy. Further verbose, stress
and measurement runs are excluded. These figures describe verification work only.

| Host | Configuration | CTest | Elapsed |
| --- | --- | ---: | ---: |
| Windows | Debug AUTO | 2.56 | 9.78 |
| Windows | Release AUTO | 2.59 | 10.28 |
| Windows | Debug OFF | 2.40 | 7.63 |
| Fedora | Debug AUTO | 0.33 | 12.23 |
| Fedora | Release AUTO | 0.29 | 15.39 |
| Fedora | Debug OFF | 0.28 | 11.48 |

### Measurement series

[Registry observations](registry.csv) preserve displayed means and total ordinary scalar
allocations. Early, initial and review distinguish preliminary logs, the pre-correction
verification series and separate corrective review logs. Windows 11 and Fedora 44 WSL used
Ninja 1.13.2 and CMake 4.2.3 and 4.3.0 respectively for initial verification.
Select `initial`, Release for the original report. Round ns to two decimals or divide
construction ns by one million and round to two decimals for the reported ms.
Review logs include additional timings, without re-establishing the earlier latency figures.
Review warm counts were zero with nonzero control counts. Raw individual samples are absent.

After an AUTO build run `build/release/universal_registry_allocation_tests --measure`
(add `.exe` on Windows). [benchmarks](../../tests/registry/allocation.cpp) uses steady-clock
means over `n` operations, a text attachment control, construction excluding input assembly
and destruction, absent lookup, rotating successful owned descriptions including policy,
direct counter calls, first lazy call and warm calls on the transferred counter.
The checksum consumes results. Synthetic definitions share a type. The counter misses
other threads, direct allocators and over-aligned allocation. Optimizer and scheduling
effects preclude OS rankings. None of these samples qualifies the
[minimal profile](../architecture/performance.md#aspirational-v010-targets).
